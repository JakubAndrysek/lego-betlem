idf_component_register(SRCS "app_main.cpp" "auth_policy.cpp" "wifi_ap_policy.cpp" "safe_json.cpp" "web_transport.cpp" "web_redirect.cpp" "lighting_core.cpp" "lighting_pwm.cpp" "lighting_service.cpp" "clock_core.cpp" "board_state.cpp" "board_io.cpp" "relay_core.cpp" "bank_protocol.cpp" "device_settings.cpp" "settings_core.cpp" "password_kdf.cpp"
  INCLUDE_DIRS "." REQUIRES esp_http_server esp_https_server esp_http_client esp_wifi esp_netif esp_event nvs_flash esp_driver_gpio esp_driver_gptimer esp_driver_rmt esp_timer json mbedtls
  EMBED_TXTFILES "web/index.html")

# Secrets go through a private generated header, never compile definitions or sdkconfig.
set(provisioning_dir "${CMAKE_CURRENT_BINARY_DIR}/private")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_LIST_DIR}/../../tools/provisioning_header.py"
  "${CMAKE_CURRENT_LIST_DIR}/../../tools/tls_material.py"
  "${CMAKE_CURRENT_LIST_DIR}/../../tools/web_csp.py")
file(MAKE_DIRECTORY "${provisioning_dir}")
if(CONFIG_BETLEM_SIMULATION_BOOTSTRAP_PASSWORD)
  # Public simulation builds never read or embed the real local .env.
  file(WRITE "${provisioning_dir}/provisioning_secret.h"
    "#pragma once\n#define BETLEM_SETUP_PASSWORD CONFIG_BETLEM_SIMULATION_BOOTSTRAP_PASSWORD\n")
else()
  set(provisioning_env "${CMAKE_CURRENT_LIST_DIR}/../../.env")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${provisioning_env}")
  execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/provisioning_header.py"
    --env "${provisioning_env}" --output "${provisioning_dir}/provisioning_secret.h"
    RESULT_VARIABLE provisioning_result)
  if(NOT provisioning_result EQUAL 0)
    message(FATAL_ERROR "Set BETLEM_SETUP_PASSWORD in local ignored .env before building hardware firmware")
  endif()
endif()
target_include_directories(${COMPONENT_LIB} PRIVATE "${provisioning_dir}")

if(CONFIG_BETLEM_WEB_HTTPS)
  if(CONFIG_BETLEM_SIMULATION_BOOTSTRAP_PASSWORD)
    message(FATAL_ERROR "Public simulation profile must not embed private TLS material")
  endif()
  execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/tls_material.py"
    --env "${provisioning_env}" --directory "${CMAKE_CURRENT_LIST_DIR}/../../.device-local/tls"
    --output "${provisioning_dir}/tls_credentials.h" RESULT_VARIABLE tls_result)
  if(NOT tls_result EQUAL 0)
    message(FATAL_ERROR "Local device TLS provisioning failed")
  endif()
  # Time passing does not trigger CMake reconfiguration. Check expiry on every
  # incremental build as well; unchanged credentials leave the header untouched.
  add_custom_target(betlem_tls_material
    COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/tls_material.py"
      --env "${provisioning_env}" --directory "${CMAKE_CURRENT_LIST_DIR}/../../.device-local/tls"
      --output "${provisioning_dir}/tls_credentials.h"
    VERBATIM)
  add_dependencies(${COMPONENT_LIB} betlem_tls_material)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/web/index.html")
execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/web_csp.py"
  --source "${CMAKE_CURRENT_LIST_DIR}/web/index.html" --output "${provisioning_dir}/web_csp.h"
  RESULT_VARIABLE csp_result)
if(NOT csp_result EQUAL 0)
  message(FATAL_ERROR "Web CSP generation failed")
endif()
