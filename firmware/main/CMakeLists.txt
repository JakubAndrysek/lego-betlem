idf_component_register(SRCS "app_main.cpp" "motor_core.cpp" "bank_protocol.cpp" "device_settings.cpp" "settings_core.cpp" "password_kdf.cpp"
  INCLUDE_DIRS "." REQUIRES esp_http_server esp_http_client esp_wifi esp_netif esp_event nvs_flash esp_driver_gpio esp_driver_ledc esp_timer json mbedtls
  EMBED_TXTFILES "web/index.html")
