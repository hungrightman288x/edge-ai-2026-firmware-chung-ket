#include "infer.h"
#include <math.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"
#include "answer.h"
#include "model_config.h"

static const char *TAG = "infer";

/* esp-nn 1.5.0 (khoa trong dependencies.lock): chia kernel cho 2 nhan, ket qua trung tung bit voi 1 nhan (esp_nn_multicore.h).
 * Khai bao tay de khong phai them esp-nn vao manifest (doi dependencies.lock); ham luon duoc bien dich (stub khi khong ho tro). */
extern "C" void esp_nn_dual_core_enable(void);
extern "C" void esp_nn_dual_core_disable(void);
extern "C" bool esp_nn_dual_core_active(void);

static tflite::MicroInterpreter *s_det, *s_txt;
static uint8_t *s_det_arena;         /* giu lai de dung lai interpreter khi doi noi dat trong so */
static uint8_t *s_det_w_psram;       /* ban sao trong so detection trong PSRAM (NULL = doc tu flash) */
static int8_t s_lut[256];            /* pixel 0..255 -> int8 da luong tu hoa (theo scale/zero point cua input) */
static det_work_t *s_work;           /* bo nho tam giai ma + NMS (PSRAM) */
static const int DET_STRIDES[3] = DET_STRIDES_INIT;
static const int DET_OUT_INDEX[6] = DET_OUT_INDEX_INIT;

static tflite::MicroInterpreter *load(const unsigned char *data, int arena_kb, const char *name, uint8_t **arena_out = nullptr)
{
    static tflite::MicroMutableOpResolver<RESOLVER_SIZE> ops;
    static bool ops_ready;
    if (!ops_ready) { REGISTER_OPS(ops); ops_ready = true; }
    const tflite::Model *model = tflite::GetModel(data);
    if (model->version() != TFLITE_SCHEMA_VERSION) { ESP_LOGE(TAG, "%s: sai schema version", name); return nullptr; }
    uint8_t *arena = (uint8_t *)heap_caps_aligned_alloc(16, arena_kb * 1024, MALLOC_CAP_SPIRAM);
    if (!arena) { ESP_LOGE(TAG, "%s: khong cap phat duoc %d KB PSRAM", name, arena_kb); return nullptr; }
    auto *it = new tflite::MicroInterpreter(model, ops, arena, arena_kb * 1024);
    if (it->AllocateTensors() != kTfLiteOk) {
        ESP_LOGE(TAG, "%s: AllocateTensors loi (xem log op thieu)", name);
        delete it;
        heap_caps_free(arena);
        return nullptr;
    }
    if (arena_out) *arena_out = arena;
    ESP_LOGI(TAG, "%s OK | arena dung %u / %d KB", name, (unsigned)it->arena_used_bytes() / 1024, arena_kb);
    return it;
}

int infer_init(void)
{
    s_det = load(DET_MODEL_DATA, DET_ARENA_KB, "detection", &s_det_arena);
    s_txt = load(TXT_MODEL_DATA, TXT_ARENA_KB, "textcnn");
    s_work = (det_work_t *)heap_caps_malloc(sizeof(det_work_t), MALLOC_CAP_SPIRAM);
    if (!s_det || !s_txt || !s_work) { s_det = s_txt = nullptr; return -1; }

    TfLiteTensor *in = s_det->input(0);
    if (in->type != kTfLiteInt8 || in->dims->size != 4 || in->dims->data[1] != DET_IN_H || in->dims->data[2] != DET_IN_W ||
        in->dims->data[3] != 3 || s_det->outputs_size() != 6) {
        ESP_LOGE(TAG, "detection: can input int8 1x%dx%dx3 va 6 output", DET_IN_H, DET_IN_W);
        s_det = s_txt = nullptr;
        return -1;
    }
    for (int j = 0; j < 6; j++) {   /* kiem thu tu output: box co 4*reg_max kenh, cls co DET_NC kenh, h giam theo tang */
        TfLiteTensor *o = s_det->output(DET_OUT_INDEX[j]);
        int want_c = j % 2 ? DET_NC : 4 * DET_REG_MAX, want_h = (DET_IN_H + 2 * DET_PAD_TOP) / DET_STRIDES[j / 2];
        if (o->type != kTfLiteInt8 || o->dims->data[3] != want_c || o->dims->data[1] != want_h) {
            ESP_LOGE(TAG, "detection: output %d sai shape/thu tu", DET_OUT_INDEX[j]);
            s_det = s_txt = nullptr;
            return -1;
        }
    }
    for (int v = 0; v < 256; v++)
        s_lut[v] = (int8_t)fminf(127, fmaxf(-128, roundf(v / 255.f / in->params.scale + in->params.zero_point)));

    TfLiteTensor *ti = s_txt->input(0), *to = s_txt->output(0);
    if (ti->type != kTfLiteInt32 || ti->dims->data[ti->dims->size - 1] != TXT_SEQ_LEN ||
        to->dims->data[to->dims->size - 1] != NUM_INTENTS) {
        ESP_LOGE(TAG, "textcnn: can input int32 [1,%d], output %d intent", TXT_SEQ_LEN, NUM_INTENTS);
        s_det = s_txt = nullptr;
        return -1;
    }
    ESP_LOGI(TAG, "vocab %d tu | input det %dx%d (model tu dem %d hang)", vocab_len + 2, DET_IN_H, DET_IN_W, DET_PAD_TOP);
    return 0;
}

int infer_set_dual_core(int on)
{
    if (on && !esp_nn_dual_core_active()) esp_nn_dual_core_enable();   /* goi tu task httpd (ghim nhan 0) -> worker o nhan 1 */
    if (!on && esp_nn_dual_core_active()) esp_nn_dual_core_disable();  /* httpd xu ly tuan tu -> khong co Invoke dang chay */
    ESP_LOGI(TAG, "esp-nn 2 nhan: %s", esp_nn_dual_core_active() ? "BAT" : "tat");
    return esp_nn_dual_core_active() ? 1 : 0;
}

int infer_dual_core_active(void) { return esp_nn_dual_core_active() ? 1 : 0; }

int infer_set_det_weights_psram(int on)
{
    if (!s_det || (on != 0) == (s_det_w_psram != nullptr)) return infer_det_weights_psram();
    const unsigned char *src = DET_MODEL_DATA;
    uint8_t *copy = nullptr;
    if (on) {
        copy = (uint8_t *)heap_caps_aligned_alloc(16, DET_MODEL_LEN, MALLOC_CAP_SPIRAM);
        if (!copy) { ESP_LOGE(TAG, "khong du PSRAM chep %u B trong so", (unsigned)DET_MODEL_LEN); return infer_det_weights_psram(); }
        memcpy(copy, DET_MODEL_DATA, DET_MODEL_LEN);
        src = copy;
    }
    delete s_det;                      /* dung lai interpreter tren ban trong so moi (cung model -> cung input/output) */
    heap_caps_free(s_det_arena);
    s_det = load(src, DET_ARENA_KB, on ? "detection (trong so PSRAM)" : "detection (trong so flash)", &s_det_arena);
    if (s_det_w_psram) heap_caps_free(s_det_w_psram);
    s_det_w_psram = copy;
    if (!s_det) {                      /* khong xay ra neu lan nap dau da OK; van co duong lui ve flash */
        if (s_det_w_psram) { heap_caps_free(s_det_w_psram); s_det_w_psram = nullptr; }
        s_det = load(DET_MODEL_DATA, DET_ARENA_KB, "detection (lui ve flash)", &s_det_arena);
    }
    return infer_det_weights_psram();
}

int infer_det_weights_psram(void) { return s_det_w_psram != nullptr; }

unsigned infer_det_arena_used(void) { return s_det ? (unsigned)s_det->arena_used_bytes() : 0; }
unsigned infer_txt_arena_used(void) { return s_txt ? (unsigned)s_txt->arena_used_bytes() : 0; }

void rgb565be_to_rgb888(const uint8_t *src, uint8_t *dst, int n)
{
    for (int i = 0; i < n; i++) {
        unsigned v = (src[2 * i] << 8) | src[2 * i + 1];
        unsigned r = v >> 11, g = (v >> 5) & 0x3f, b = v & 0x1f;
        dst[3 * i] = (uint8_t)((r << 3) | (r >> 2));
        dst[3 * i + 1] = (uint8_t)((g << 2) | (g >> 4));
        dst[3 * i + 2] = (uint8_t)((b << 3) | (b >> 2));
    }
}

void infer_det_load_rgb888(const uint8_t *rgb)
{
    if (!s_det) return;
    int8_t *in = s_det->input(0)->data.int8;
    for (int i = 0; i < IMG_BYTES; i++) in[i] = s_lut[rgb[i]];
}

void infer_det_load_rgb565be(const uint8_t *fb, uint8_t *copy888)
{
    if (!s_det) return;
    int8_t *in = s_det->input(0)->data.int8;
    uint8_t px[3 * 64];
    for (int i = 0; i < IMG_W * IMG_H; i += 64) {
        rgb565be_to_rgb888(fb + 2 * i, px, 64);
        for (int k = 0; k < 3 * 64; k++) in[3 * i + k] = s_lut[px[k]];
        if (copy888) memcpy(copy888 + 3 * i, px, sizeof px);
    }
}

int infer_det_invoke(void)
{
    if (!s_det) return -1;
    return s_det->Invoke() == kTfLiteOk ? 0 : -1;
}

int infer_det_outputs(qtensor_t q[6])
{
    if (!s_det) return -1;
    for (int j = 0; j < 6; j++) {
        TfLiteTensor *o = s_det->output(DET_OUT_INDEX[j]);
        q[j] = (qtensor_t){o->data.int8, o->dims->data[1], o->dims->data[2], o->dims->data[3], o->params.scale,
                           o->params.zero_point};
    }
    return 0;
}

/* Nut hau xu ly cua duong tra loi (/ask): model_config.h (chon tren val camera, buoc 4.6) */
static const det_post_t s_post = {ANSWER_CONF_CLASS, ANSWER_IOU_XCLS, ANSWER_MIN_AREA};

int infer_det_decode(float conf, float iou, det_t *out, int max, int use_post)
{
    qtensor_t q[6];
    if (infer_det_outputs(q) != 0) return -1;
    return dfl_decode_nms(q, DET_STRIDES, DET_REG_MAX, DET_PAD_TOP, IMG_W, IMG_H, conf, iou, out, max, s_work,
                          use_post ? &s_post : nullptr);
}

int infer_detect(float conf, float iou, det_t *out, int max)
{
    if (infer_det_invoke() != 0) return -1;
    return infer_det_decode(conf, iou, out, max, 1);
}

int infer_intent(const question_t *q)
{
    if (!s_txt) return -1;
    TfLiteTensor *in = s_txt->input(0);
    memcpy(in->data.i32, q->ids, TXT_SEQ_LEN * sizeof(int32_t));
    if (s_txt->Invoke() != kTfLiteOk) return -1;
    const TfLiteTensor *t = s_txt->output(0);
    const int8_t *o = t->data.int8;                   /* scale > 0 -> argmax int8 = argmax logit */
    int best = 0;
    for (int k = 1; k < NUM_INTENTS; k++) if (o[k] > o[best]) best = k;
#if defined(INTENT_REJECT_P)
    /* I.6: xac suat softmax lop cao nhat < INTENT_REJECT_P -> OUT_OF_SCOPE. p_max = 1 / sum_k exp((o_k - o_best) * scale)
     * (zero_point triet tieu). Giong cham_mo_phong.py / intent_nguong.py. */
    if (INTENT_REJECT_P > 0.0f) {
        float sum = 0.0f;
        for (int k = 0; k < NUM_INTENTS; k++) sum += expf((float)(o[k] - o[best]) * t->params.scale);
        if (1.0f / sum < INTENT_REJECT_P) {
            for (int k = 0; k < NUM_INTENTS; k++) if (!strcmp(INTENT_NAMES[k], "OUT_OF_SCOPE")) return k;
        }
    }
#endif
    return best;
}
