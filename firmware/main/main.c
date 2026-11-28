/*
 * Firmware chung ket cua doi (sua tu baseline BTC b06f12e4; phan WiFi/AP giu nguyen ban BTC).
 *   POST /ask          {"q": "..."} (UTF-8, co dau/khong dau) -> TextCNN + camera + detector -> {"answer": "..."} (the le VI.1)
 *                      /ask?debug=1: them intent, lop/vung trich duoc, box, thoi gian tung buoc
 *   GET  /last         JSON chi tiet luot /ask gan nhat;  GET /last.rgb: frame RGB888 320x240 cua luot do
 *   GET  /capture.rgb  chup 1 frame MOI -> RGB888 320x240 (230400 byte; cung ham doi mau nhu luc suy luan) de thu du lieu
 *   POST /run          body = 230400 byte RGB888 [+ cau hoi UTF-8]; ?conf=&iou= (mac dinh nguong tra loi); ?post=1: them nut
 *                      hau xu ly cua model_config.h (nhu /ask; mac dinh tat de so voi Python);
 *                      ?raw=1: tra 6 dau ra int8 tho (box_P3, cls_P3, ..., cls_P5 noi tiep) de so tung byte voi PC
 *   GET  /info         model, arena, nguong, trang thai toc do
 *   GET  /cfg          ?dual=0|1 (esp-nn 2 nhan) &wpsram=0|1 (trong so detection trong PSRAM): doi luc chay de do A/B, tra trang thai
 *   GET  /             trang web;  GET :81/stream  MJPEG camera
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "nvs_flash.h"
#include "cJSON.h"
#include "answer.h"
#include "cam.h"
#include "infer.h"
#include "model_config.h"

#define MAX_Q    512    /* byte UTF-8 toi da cua cau hoi */
#define MAX_BODY 2048   /* body JSON /ask toi da */

static const char *TAG = "main";
static EventGroupHandle_t s_ev;
#define BIT_GOT_IP BIT0
#define BIT_FAIL   BIT1
static int s_retry;
static bool s_ap_mode, s_connected_once;

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_ap_mode) return;
        if (s_connected_once || s_retry < CONFIG_WIFI_MAX_RETRY) {
            s_retry++;
            ESP_LOGW(TAG, "Mat ket noi WiFi, thu lai (%d)", s_retry);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_ev, BIT_FAIL);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = data;
        s_retry = 0;
        s_connected_once = true;
        ESP_LOGI(TAG, "==> Mo trinh duyet: http://" IPSTR "/", IP2STR(&e->ip_info.ip));
        xEventGroupSetBits(s_ev, BIT_GOT_IP);
    }
}

static void start_softap(void)
{
    s_ap_mode = true;
    esp_wifi_stop();
    wifi_config_t ap = {0};
    strlcpy((char *)ap.ap.ssid, CONFIG_AP_SSID, sizeof(ap.ap.ssid));
    strlcpy((char *)ap.ap.password, CONFIG_AP_PASSWORD, sizeof(ap.ap.password));
    ap.ap.ssid_len = strlen(CONFIG_AP_SSID);
    ap.ap.channel = 6;
    ap.ap.max_connection = 4;
    ap.ap.authmode = strlen(CONFIG_AP_PASSWORD) >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGW(TAG, "==> Che do AP: ket noi WiFi \"%s\" (pass \"%s\") roi mo http://192.168.4.1/",
             CONFIG_AP_SSID, CONFIG_AP_PASSWORD);
}

static void wifi_start(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    s_ev = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL));

    if (strlen(CONFIG_WIFI_SSID) == 0) {
        start_softap();
    } else {
        wifi_config_t sta = {0};
        strlcpy((char *)sta.sta.ssid, CONFIG_WIFI_SSID, sizeof(sta.sta.ssid));
        strlcpy((char *)sta.sta.password, CONFIG_WIFI_PASSWORD, sizeof(sta.sta.password));
        /* 20/11: quet het kenh, chon diem phat song manh nhat (mac dinh: diem dau tien gap -> dinh bo phat phu yeu) */
        sta.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        sta.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
        ESP_ERROR_CHECK(esp_wifi_start());
        ESP_LOGI(TAG, "Dang ket noi WiFi \"%s\"...", CONFIG_WIFI_SSID);
        EventBits_t b = xEventGroupWaitBits(s_ev, BIT_GOT_IP | BIT_FAIL, pdFALSE, pdFALSE,
                                            pdMS_TO_TICKS(20000));
        if (!(b & BIT_GOT_IP)) {
            ESP_LOGW(TAG, "Khong ket noi duoc WiFi -> chuyen sang AP du phong");
            start_softap();
        }
    }
    esp_wifi_set_ps(WIFI_PS_NONE);
}

extern const char index_html[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");
static uint8_t *s_body;      /* PSRAM: body /run (anh + cau hoi), cung la bo dem cho /capture.rgb */
static uint8_t *s_last_rgb;  /* PSRAM: frame RGB888 cua luot /ask gan nhat */

typedef struct {             /* luot /ask gan nhat (httpd xu ly tuan tu trong 1 task -> khong can khoa) */
    char q[MAX_Q + 1];
    question_t qq;
    int intent, n, has_frame, cam_err;
    det_t d[DET_MAX_BOXES];
    char answer[256];
    int ms_txt, ms_cam, ms_det, ms_total;
} ask_result_t;
static ask_result_t s_last;
static unsigned s_seq;

static void cors(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
}

static int ms_since(int64_t t0) { return (int)((esp_timer_get_time() - t0 + 500) / 1000); }

static float query_float(httpd_req_t *req, const char *key, float def)
{
    char qs[128], v[32];
    if (httpd_req_get_url_query_str(req, qs, sizeof qs) == ESP_OK && httpd_query_key_value(qs, key, v, sizeof v) == ESP_OK)
        return strtof(v, NULL);
    return def;
}

static int recv_all(httpd_req_t *req, uint8_t *buf, size_t len)
{
    for (size_t got = 0; got < len;) {
        int r = httpd_req_recv(req, (char *)buf + got, len - got);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) return -1;
        got += r;
    }
    return 0;
}

static cJSON *dets_json(const det_t *d, int n)
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "c", CLASS_NAMES[d[i].cls]);
        cJSON_AddNumberToObject(o, "s", d[i].score);
        cJSON *bb = cJSON_AddArrayToObject(o, "b");   /* pixel tren anh 320x240 */
        const float b[4] = {d[i].x1, d[i].y1, d[i].x2, d[i].y2};
        for (int k = 0; k < 4; k++) cJSON_AddItemToArray(bb, cJSON_CreateNumber(b[k]));
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

static esp_err_t send_json(httpd_req_t *req, cJSON *root)
{
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!s) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "het bo nho");
    cors(req);
    httpd_resp_set_type(req, "application/json");
    esp_err_t e = httpd_resp_sendstr(req, s);
    cJSON_free(s);
    return e;
}

static cJSON *last_json(void)
{
    static const char *const REG[3] = {"ben trai", "o giua", "ben phai"};
    cJSON *r = cJSON_CreateObject();
    cJSON_AddNumberToObject(r, "seq", s_seq);
    cJSON_AddStringToObject(r, "q", s_last.q);
    cJSON_AddStringToObject(r, "clean", s_last.qq.clean);
    cJSON_AddStringToObject(r, "intent", s_last.intent >= 0 ? INTENT_NAMES[s_last.intent] : "");
    cJSON *ids = cJSON_AddArrayToObject(r, "ids");
    for (int i = 0; i < TXT_SEQ_LEN; i++) cJSON_AddItemToArray(ids, cJSON_CreateNumber(s_last.qq.ids[i]));
    cJSON *asked = cJSON_AddArrayToObject(r, "asked");
    for (int i = 0; i < s_last.qq.n_asked; i++) cJSON_AddItemToArray(asked, cJSON_CreateString(CLASS_NAMES[s_last.qq.asked[i]]));
    cJSON_AddStringToObject(r, "region", s_last.qq.region >= 0 ? REG[s_last.qq.region] : "");
    cJSON_AddItemToObject(r, "dets", dets_json(s_last.d, s_last.n));
    cJSON_AddStringToObject(r, "answer", s_last.answer);
    cJSON_AddBoolToObject(r, "frame", s_last.has_frame);
    cJSON_AddNumberToObject(r, "cam_err", s_last.cam_err);
    cJSON_AddNumberToObject(r, "ms_txt", s_last.ms_txt);
    cJSON_AddNumberToObject(r, "ms_cam", s_last.ms_cam);
    cJSON_AddNumberToObject(r, "ms_det", s_last.ms_det);
    cJSON_AddNumberToObject(r, "ms_total", s_last.ms_total);
    return r;
}

static void on_frame(const uint8_t *rgb565be, void *arg) { infer_det_load_rgb565be(rgb565be, s_last_rgb); }

/* Lay cau hoi tu body: JSON {"q": ...} (hoac "question"); body khong phai JSON -> ca body la cau hoi */
static void question_from_body(const char *body, char *q)
{
    q[0] = 0;
    cJSON *j = cJSON_Parse(body);
    const cJSON *v = j ? cJSON_GetObjectItemCaseSensitive(j, "q") : NULL;
    if (j && !cJSON_IsString(v)) v = cJSON_GetObjectItemCaseSensitive(j, "question");
    if (cJSON_IsString(v)) strlcpy(q, v->valuestring, MAX_Q + 1);
    else if (!j) strlcpy(q, body, MAX_Q + 1);
    cJSON_Delete(j);
}

static esp_err_t ask_post(httpd_req_t *req)
{
    int64_t t0 = esp_timer_get_time();
    static char body[MAX_BODY + 1];
    size_t len = req->content_len;
    if (len > MAX_BODY) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body qua dai");
    if (recv_all(req, (uint8_t *)body, len) != 0) return ESP_FAIL;
    body[len] = 0;

    memset(&s_last, 0, sizeof s_last);
    s_seq++;
    question_from_body(body, s_last.q);
    question_parse(s_last.q, TXT_SEQ_LEN, &s_last.qq);
    s_last.intent = infer_intent(&s_last.qq);
    s_last.ms_txt = ms_since(t0);

    /* OOS: dap an khong phu thuoc anh -> khong chup, tra loi ngay (thoi gian phan hoi duoc tinh diem) */
    if (s_last.intent < 0 || strcmp(INTENT_NAMES[s_last.intent], "OUT_OF_SCOPE")) {
        camera_pause_stream(true);
        int64_t t1 = esp_timer_get_time();
        esp_err_t ce = camera_grab(on_frame, NULL);
        s_last.ms_cam = ms_since(t1);
        if (ce == ESP_OK) {
            s_last.has_frame = 1;
            int64_t t2 = esp_timer_get_time();
            s_last.n = infer_detect(ANSWER_CONF, ANSWER_IOU, s_last.d, DET_MAX_BOXES);
            s_last.ms_det = ms_since(t2);
            if (s_last.n < 0) { ESP_LOGE(TAG, "detection loi"); s_last.n = 0; }
        } else {
            s_last.cam_err = ce;   /* van tra loi dung dinh dang (coi nhu khong thay vat) */
            ESP_LOGE(TAG, "chup anh loi 0x%x", ce);
        }
        camera_pause_stream(false);
    }
    int intent = s_last.intent >= 0 ? s_last.intent : 0;   /* TextCNN loi (chi khi nap model hong): coi la COUNT */
    make_answer(intent, &s_last.qq, s_last.d, s_last.n, IMG_W, s_last.answer, sizeof s_last.answer);
    s_last.ms_total = ms_since(t0);
    ESP_LOGI(TAG, "/ask #%u [%s] -> %s | %s | %d box | txt %d cam %d det %d tong %d ms", s_seq, s_last.q,
             s_last.intent >= 0 ? INTENT_NAMES[s_last.intent] : "?", s_last.answer, s_last.n, s_last.ms_txt, s_last.ms_cam,
             s_last.ms_det, s_last.ms_total);

    if (query_float(req, "debug", 0) != 0) return send_json(req, last_json());
    char js[300];
    snprintf(js, sizeof js, "{\"answer\":\"%s\"}", s_last.answer);   /* dap an chi gom a-z0-9_, dau cach, dau phay */
    cors(req);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, js);
}

static esp_err_t options_handler(httpd_req_t *req)   /* preflight CORS khi goi /ask tu trang web khac */
{
    cors(req);
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t last_get(httpd_req_t *req) { return send_json(req, last_json()); }

static esp_err_t last_rgb_get(httpd_req_t *req)
{
    if (!s_last.has_frame) return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "chua co frame");
    cors(req);
    httpd_resp_set_type(req, "application/octet-stream");
    return httpd_resp_send(req, (const char *)s_last_rgb, IMG_BYTES);
}

static void on_capture(const uint8_t *rgb565be, void *arg) { rgb565be_to_rgb888(rgb565be, s_body, IMG_W * IMG_H); }

static esp_err_t capture_get(httpd_req_t *req)
{
    camera_pause_stream(true);
    esp_err_t ce = camera_grab(on_capture, NULL);
    camera_pause_stream(false);
    if (ce != ESP_OK) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "chup anh loi");
    cors(req);
    httpd_resp_set_type(req, "application/octet-stream");
    return httpd_resp_send(req, (const char *)s_body, IMG_BYTES);
}

static esp_err_t run_post(httpd_req_t *req)
{
    size_t len = req->content_len;
    if (len < IMG_BYTES || len > IMG_BYTES + MAX_Q)
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body = 230400 byte RGB888 + cau hoi (tuy chon)");
    if (recv_all(req, s_body, len) != 0) return ESP_FAIL;
    char *q = (char *)s_body + IMG_BYTES;
    q[len - IMG_BYTES] = 0;
    float conf = query_float(req, "conf", ANSWER_CONF), iou = query_float(req, "iou", ANSWER_IOU);
    int raw = query_float(req, "raw", 0) != 0;

    int64_t t0 = esp_timer_get_time();
    infer_det_load_rgb888(s_body);
    if (infer_det_invoke() != 0) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "detection loi");
    int ms_det = ms_since(t0);
    if (raw) {   /* 6 dau ra int8 noi tiep theo thu tu box_P3, cls_P3, box_P4, cls_P4, box_P5, cls_P5 */
        qtensor_t t[6];
        infer_det_outputs(t);
        char ms[16];
        snprintf(ms, sizeof ms, "%d", ms_det);
        cors(req);
        httpd_resp_set_type(req, "application/octet-stream");
        httpd_resp_set_hdr(req, "X-Ms-Det", ms);
        for (int j = 0; j < 6; j++)
            if (httpd_resp_send_chunk(req, (const char *)t[j].data, t[j].h * t[j].w * t[j].c) != ESP_OK) return ESP_FAIL;
        return httpd_resp_send_chunk(req, NULL, 0);
    }
    static det_t d[DET_MAX_BOXES];
    int64_t t1 = esp_timer_get_time();
    int n = infer_det_decode(conf, iou, d, DET_MAX_BOXES, query_float(req, "post", 0) != 0);
    int ms_dec = ms_since(t1);
    if (n < 0) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "giai ma loi");
    cJSON *r = cJSON_CreateObject();
    cJSON_AddNumberToObject(r, "ms_det", ms_det);
    cJSON_AddNumberToObject(r, "ms_decode", ms_dec);
    cJSON_AddItemToObject(r, "dets", dets_json(d, n));
    if (strspn(q, " ") < strlen(q)) {   /* co cau hoi -> intent + dap an tren anh tai len */
        static question_t qq;
        static char ans[256];
        question_parse(q, TXT_SEQ_LEN, &qq);
        int intent = infer_intent(&qq);
        if (intent >= 0) {
            make_answer(intent, &qq, d, n, IMG_W, ans, sizeof ans);
            cJSON_AddStringToObject(r, "intent", INTENT_NAMES[intent]);
            cJSON_AddStringToObject(r, "answer", ans);
        }
    }
    ESP_LOGI(TAG, "/run %d box (conf %.3f iou %.2f), det %d ms, giai ma %d ms", n, conf, iou, ms_det, ms_dec);
    return send_json(req, r);
}

static esp_err_t info_get(httpd_req_t *req)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "det_sha256", DET_SHA256);
    cJSON_AddStringToObject(r, "txt_sha256", TXT_SHA256);
    cJSON_AddNumberToObject(r, "det_arena_used", infer_det_arena_used());
    cJSON_AddNumberToObject(r, "txt_arena_used", infer_txt_arena_used());
    cJSON_AddNumberToObject(r, "det_arena_kb", DET_ARENA_KB);
    cJSON_AddNumberToObject(r, "answer_conf", ANSWER_CONF);
    cJSON_AddNumberToObject(r, "answer_iou", ANSWER_IOU);
    cJSON_AddNumberToObject(r, "intent_reject_p", INTENT_REJECT_P);
    static const float conf_cls[DET_NC] = ANSWER_CONF_CLASS;
    cJSON_AddItemToObject(r, "answer_conf_class", cJSON_CreateFloatArray(conf_cls, DET_NC));
    cJSON_AddNumberToObject(r, "answer_iou_xcls", ANSWER_IOU_XCLS);
    cJSON_AddNumberToObject(r, "answer_min_area", ANSWER_MIN_AREA);
    cJSON_AddBoolToObject(r, "dual_core", infer_dual_core_active());
    cJSON_AddBoolToObject(r, "weights_psram", infer_det_weights_psram());
    cJSON_AddBoolToObject(r, "camera", camera_ok());
    cJSON_AddNumberToObject(r, "free_psram", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    cJSON_AddNumberToObject(r, "free_internal", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    return send_json(req, r);
}

static esp_err_t cfg_get(httpd_req_t *req)   /* chay trong task httpd (nhan 0, tuan tu) -> khong co Invoke dang chay */
{
    float d = query_float(req, "dual", -1), w = query_float(req, "wpsram", -1);
    if (d >= 0) infer_set_dual_core(d != 0);
    if (w >= 0) infer_set_det_weights_psram(w != 0);
    return info_get(req);
}

static esp_err_t index_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, index_html, index_html_end - index_html);
}

void app_main(void)
{
    s_body = heap_caps_malloc(IMG_BYTES + MAX_Q + 1, MALLOC_CAP_SPIRAM);
    s_last_rgb = heap_caps_malloc(IMG_BYTES, MALLOC_CAP_SPIRAM);
    ESP_ERROR_CHECK(s_body && s_last_rgb ? ESP_OK : ESP_ERR_NO_MEM);
    s_last.intent = -1;
    if (infer_init() != 0) ESP_LOGE(TAG, "Nap model loi -> /ask, /run khong dung duoc");
    infer_set_dual_core(BOOT_DUAL_CORE);           /* app_main o nhan 0 = nhan cua task httpd ben duoi; worker esp-nn o nhan 1 */
    infer_set_det_weights_psram(BOOT_WEIGHTS_PSRAM);
    ESP_LOGI(TAG, "arena dung: detection %u B, textcnn %u B | PSRAM trong %u B", infer_det_arena_used(), infer_txt_arena_used(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    wifi_start();

    httpd_handle_t h;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 16 * 1024;   /* Invoke() chay trong task httpd */
    cfg.core_id = 0;              /* ghim nhan 0: esp-nn 2 nhan can luong goi o nhan khac worker (nhan 1) */
    cfg.max_uri_handlers = 12;
    cfg.lru_purge_enable = true;
    ESP_ERROR_CHECK(httpd_start(&h, &cfg));
    static const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = index_get},
        {.uri = "/ask", .method = HTTP_POST, .handler = ask_post},
        {.uri = "/ask", .method = HTTP_OPTIONS, .handler = options_handler},
        {.uri = "/last", .method = HTTP_GET, .handler = last_get},
        {.uri = "/last.rgb", .method = HTTP_GET, .handler = last_rgb_get},
        {.uri = "/capture.rgb", .method = HTTP_GET, .handler = capture_get},
        {.uri = "/run", .method = HTTP_POST, .handler = run_post},
        {.uri = "/info", .method = HTTP_GET, .handler = info_get},
        {.uri = "/cfg", .method = HTTP_GET, .handler = cfg_get},
    };
    for (size_t i = 0; i < sizeof uris / sizeof uris[0]; i++) ESP_ERROR_CHECK(httpd_register_uri_handler(h, &uris[i]));

    if (camera_web_start() != ESP_OK) ESP_LOGW(TAG, "Khong co camera -> /ask tra loi nhu khong thay vat; /run van dung duoc");
}
