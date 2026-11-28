# Model + tu dien: sinh bang tools/_chungket/export_c.py (xem main/models/README.md)
set(MODEL_SRCS models/det_model.cc models/textcnn_model.cc models/vocab.cc models/phrases.cc)
foreach(f ${MODEL_SRCS} models/model_meta.h)
    if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/${f})
        message(FATAL_ERROR "Thieu main/${f} - xem main/models/README.md")
    endif()
endforeach()

idf_component_register(
    SRCS "main.c" "infer.cc" "cam.c" "text_norm.c" "detect_dfl.c" "answer.c" ${MODEL_SRCS}
    INCLUDE_DIRS "." "models"
    EMBED_FILES "index.html"
    REQUIRES esp_wifi esp_netif esp_event nvs_flash esp_http_server esp_timer json
)
