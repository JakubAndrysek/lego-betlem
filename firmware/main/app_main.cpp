#include "relay_core.h"
#include "lighting_service.h"
#include "clock_core.h"
#include "board_io.h"
#include "board_pins.h"
#include "bank_protocol.h"
#include "device_settings.h"
#include "settings_core.h"
#include "esp_crt_bundle.h"
#include <ctime>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
static const char *TAG="betlem";
static RelayConfig config;
static PowerController engine;
static SemaphoreHandle_t lock;
static char poll_state[64]="disabled", donor[80]="", message[160]="";
static uint64_t last_id=0;
static int poll_http_status=0;
static int64_t last_poll_ms=0;
static int64_t now_ms(){return esp_timer_get_time()/1000;}
class Guard { public: Guard(){xSemaphoreTake(lock,portMAX_DELAY);} ~Guard(){xSemaphoreGive(lock);} };
static esp_err_t save_blob(const char *key,const void *data,size_t size){
    nvs_handle_t h; esp_err_t e=nvs_open("relay",NVS_READWRITE,&h); if(e!=ESP_OK)return e;
    e=nvs_set_blob(h,key,data,size); if(e==ESP_OK)e=nvs_commit(h); nvs_close(h);return e;
}
static void load_storage(){
    config=RelayConfig{};nvs_handle_t h;
    if(nvs_open("relay",NVS_READONLY,&h)==ESP_OK){
        RelayConfig c{};size_t n=sizeof(c);
        if(nvs_get_blob(h,"config",&c,&n)==ESP_OK&&n==sizeof(c)&&valid_relay_config(c))config=c;
        nvs_close(h);
    }
    engine.configure(config,now_ms());
}
static void init_outputs(){
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
    // Load the inactive level before enabling the output drivers.
    for(int pin:{MEGA_RELAY_PIN,RESERVED_RELAY_PIN}){
        ESP_ERROR_CHECK(gpio_set_level(gpio_num_t(pin),RELAY_INACTIVE_LEVEL));
        ESP_ERROR_CHECK(gpio_set_direction(gpio_num_t(pin),GPIO_MODE_OUTPUT));
    }
#else
    ESP_LOGW(TAG,"DRY RUN: relay GPIO outputs disabled");
#endif
}
static void apply_outputs(){
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
    ESP_ERROR_CHECK(gpio_set_level(gpio_num_t(MEGA_RELAY_PIN),engine.relay_on?RELAY_ACTIVE_LEVEL:RELAY_INACTIVE_LEVEL));
    ESP_ERROR_CHECK(gpio_set_level(gpio_num_t(RESERVED_RELAY_PIN),RELAY_INACTIVE_LEVEL));
#endif
}
static void relay_task(void*){
    TickType_t last=xTaskGetTickCount();
    while(true){ {Guard g;engine.tick(config,now_ms());apply_outputs();} vTaskDelayUntil(&last,pdMS_TO_TICKS(20)); }
}
static void board_task(void*){
    BootHold button;
    while(true){
        BoardState state;{Guard g;state.relay_on=engine.relay_on;}
        const auto network=device_network_status();
        state.connected=network.connected;state.ap_active=network.ap_active;
        state.wifi_configured=network.wifi_configured;state.service_mode=network.service_mode;
        state.button_down=board_boot_pressed();
        const int64_t now=now_ms();
        if(button.update(state.button_down,now))device_request_service_ap();
        board_show_status(state,now);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
static cJSON *config_json(){
    cJSON *root=cJSON_CreateObject();Guard g;
    cJSON_AddNumberToObject(root,"version",config.version);
    cJSON_AddBoolToObject(root,"demo_enabled",config.demo_enabled);
    cJSON_AddNumberToObject(root,"demo_interval_s",config.demo_interval_s);
    cJSON_AddNumberToObject(root,"demo_duration_s",config.demo_duration_s);
    cJSON_AddNumberToObject(root,"manual_duration_s",config.manual_duration_s);
    cJSON_AddNumberToObject(root,"donation_duration_s",config.donation_duration_s);
    cJSON_AddNumberToObject(root,"max_run_s",config.max_run_s);
    return root;
}
static esp_err_t json_reply(httpd_req_t *r,cJSON *json){
    char *s=cJSON_PrintUnformatted(json);cJSON_Delete(json);
    if(!s)return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"out of memory");
    httpd_resp_set_type(r,"application/json");httpd_resp_set_hdr(r,"Cache-Control","no-store");
    esp_err_t result=httpd_resp_sendstr(r,s);cJSON_free(s);return result;
}
static cJSON *read_json(httpd_req_t *r){
    if(r->content_len<=0||r->content_len>12000)return nullptr;
    std::string data(r->content_len,'\0');int got=0;
    while(got<r->content_len){int n=httpd_req_recv(r,&data[got],r->content_len-got);if(n<=0)return nullptr;got+=n;}
    return cJSON_ParseWithLength(data.c_str(),data.size());
}
static bool integer(cJSON *obj,const char *key,int min,int max,int &out){
    cJSON *v=cJSON_GetObjectItemCaseSensitive(obj,key);
    if(!cJSON_IsNumber(v)||!std::isfinite(v->valuedouble)||std::floor(v->valuedouble)!=v->valuedouble||v->valuedouble<min||v->valuedouble>max)return false;
    out=int(v->valuedouble);return true;
}
static bool parse_config(cJSON *root,RelayConfig &c){
    int version=0;if(!integer(root,"version",1,1,version))return false;c.version=version;
    auto *enabled=cJSON_GetObjectItemCaseSensitive(root,"demo_enabled");if(!cJSON_IsBool(enabled))return false;
    c.demo_enabled=cJSON_IsTrue(enabled);
    return integer(root,"demo_interval_s",1,86400,c.demo_interval_s)&&
        integer(root,"max_run_s",1,3600,c.max_run_s)&&
        integer(root,"demo_duration_s",1,c.max_run_s,c.demo_duration_s)&&
        integer(root,"manual_duration_s",1,c.max_run_s,c.manual_duration_s)&&
        integer(root,"donation_duration_s",1,c.max_run_s,c.donation_duration_s)&&valid_relay_config(c);
}
static esp_err_t get_config(httpd_req_t *r){if(!device_authorized(r))return ESP_OK;return json_reply(r,config_json());}
static esp_err_t put_config(httpd_req_t *r){
    if(!device_authorized(r,true))return ESP_OK;
    cJSON *j=read_json(r);RelayConfig next{};bool valid=j&&parse_config(j,next);cJSON_Delete(j);
    if(!valid)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid configuration");
    {Guard g;
        if(engine.relay_on)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"stop relay before saving");
        if(save_blob("config",&next,sizeof(next))!=ESP_OK)return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"NVS commit failed");
        config=next;engine.configure(config,now_ms());
    }
    return json_reply(r,config_json());
}
static esp_err_t get_status(httpd_req_t *r){
    if(!device_authorized(r,false))return ESP_OK;
    cJSON *j=cJSON_CreateObject();
    {Guard g;
    cJSON_AddBoolToObject(j,"running",engine.relay_on);cJSON_AddBoolToObject(j,"automation_paused",engine.automation_paused);
    cJSON_AddStringToObject(j,"source",run_source_name(engine.source));
    cJSON_AddNumberToObject(j,"relay_pin",MEGA_RELAY_PIN);
    cJSON_AddNumberToObject(j,"relay_active_level",RELAY_ACTIVE_LEVEL);
    cJSON_AddBoolToObject(j,"reserved_relay_on",false);
    cJSON_AddNumberToObject(j,"next_demo_s",config.demo_enabled&&!engine.automation_paused?std::max<int64_t>(0,(engine.next_demo_ms-now_ms()+999)/1000):-1);
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
    cJSON_AddBoolToObject(j,"dry_run",false);
#else
    cJSON_AddBoolToObject(j,"dry_run",true);
#endif
    cJSON_AddNumberToObject(j,"remaining_s",engine.relay_on?std::max<int64_t>(0,(engine.until_ms-now_ms()+999)/1000):0);
    cJSON_AddStringToObject(j,"bank_state",poll_state);cJSON_AddNumberToObject(j,"bank_http_status",poll_http_status);
    cJSON_AddNumberToObject(j,"last_poll_age_s",last_poll_ms?(now_ms()-last_poll_ms)/1000:-1);
    char id[24];std::snprintf(id,sizeof(id),"%llu",(unsigned long long)last_id);
    cJSON_AddStringToObject(j,"last_transaction_id",id);cJSON_AddStringToObject(j,"donor",donor);cJSON_AddStringToObject(j,"message",message);
    }
    // Read network state after releasing the relay lock (settings -> relay is
    // the bank task's lock order). Polling must never touch editable form data.
    const auto network=device_network_status();
    cJSON_AddBoolToObject(j,"wifi_connected",network.connected);
    cJSON_AddBoolToObject(j,"ap_active",network.ap_active);
    cJSON_AddStringToObject(j,"ip",network.ip.c_str());
    const int64_t last_sync=device_last_time_sync_ms();
    const auto clock=prague_clock(std::time(nullptr),last_sync>=0);
    cJSON_AddBoolToObject(j,"time_valid",clock.valid);
    cJSON_AddStringToObject(j,"local_time",clock.local_time.c_str());
    cJSON_AddStringToObject(j,"timezone","Europe/Prague");
    cJSON_AddStringToObject(j,"time_zone_abbreviation",clock.valid?(clock.daylight_saving?"CEST":"CET"):"");
    cJSON_AddNumberToObject(j,"utc_offset_s",clock.utc_offset_s);
    cJSON_AddBoolToObject(j,"daylight_saving",clock.daylight_saving);
    cJSON_AddNumberToObject(j,"last_time_sync_age_s",last_sync>=0?std::max<int64_t>(0,(now_ms()-last_sync)/1000):-1);
    lighting_add_status(j);
    return json_reply(r,j);
}
static esp_err_t run(httpd_req_t *r){
    if(!device_authorized(r,true))return ESP_OK;
    cJSON *j=read_json(r);bool ok=false;
    {Guard g;int seconds=config.manual_duration_s;
        ok=cJSON_IsObject(j)&&!cJSON_HasObjectItem(j,"motor_id")&&
            (!cJSON_HasObjectItem(j,"duration_s")||integer(j,"duration_s",1,config.max_run_s,seconds));
        if(ok){ok=engine.manual_start(config,seconds,now_ms());apply_outputs();}
    }
    cJSON_Delete(j);
    if(!ok)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid duration_s");
    httpd_resp_set_type(r,"application/json");return httpd_resp_sendstr(r,"{\"ok\":true}");
}
static esp_err_t stop(httpd_req_t *r){
    if(!device_authorized(r,true))return ESP_OK;
    {Guard g;engine.stop();apply_outputs();}
    httpd_resp_set_type(r,"application/json");return httpd_resp_sendstr(r,"{\"ok\":true}");
}
static esp_err_t resume(httpd_req_t *r){
    if(!device_authorized(r,true))return ESP_OK;
    {Guard g;engine.resume(config,now_ms());}
    httpd_resp_set_type(r,"application/json");return httpd_resp_sendstr(r,"{\"ok\":true}");
}
extern const unsigned char index_start[] asm("_binary_index_html_start");
extern const unsigned char index_end[] asm("_binary_index_html_end");
static esp_err_t index_page(httpd_req_t *r){httpd_resp_set_type(r,"text/html; charset=utf-8");return httpd_resp_send(r,(const char*)index_start,index_end-index_start-1);}
static void start_web(){
    httpd_handle_t server=nullptr;httpd_config_t opts=HTTPD_DEFAULT_CONFIG();opts.stack_size=8192;opts.max_uri_handlers=16;opts.lru_purge_enable=true;
    // Browser headers include localhost cookies shared with other local apps.
    opts.max_req_hdr_len=8192;
    ESP_ERROR_CHECK(httpd_start(&server,&opts));
    const httpd_uri_t routes[]={
        {"/",HTTP_GET,index_page,nullptr},{"/api/config",HTTP_GET,get_config,nullptr},{"/api/config",HTTP_PUT,put_config,nullptr},
        {"/api/status",HTTP_GET,get_status,nullptr},{"/api/run",HTTP_POST,run,nullptr},{"/api/stop",HTTP_POST,stop,nullptr},{"/api/resume",HTTP_POST,resume,nullptr}};
    for(const auto &route:routes)ESP_ERROR_CHECK(httpd_register_uri_handler(server,&route));
    device_settings_register_routes(server);
    lighting_register_routes(server);
    ESP_LOGI(TAG,"Web server ready");
}
struct BankResponse { std::string body; bool overflow=false; };
static esp_err_t receive_bank(esp_http_client_event_t *e){
    if(e->event_id==HTTP_EVENT_ON_DATA){ auto *r=(BankResponse*)e->user_data;
        if(r->body.size()+e->data_len>32768){r->overflow=true;return ESP_FAIL;}
        r->body.append((const char*)e->data,e->data_len); }
    return ESP_OK;
}
static void bank_state(const char *state,int code=0){Guard g;std::snprintf(poll_state,sizeof(poll_state),"%s",state);poll_http_status=code;last_poll_ms=now_ms();}
static void bank_task(void*){
    // Never follow redirects: the production token only goes to the fixed Fio host.
    while(true){
        DeviceSettings settings=device_settings_snapshot();
        if(settings.bank_mode==BankMode::Disabled){bank_state("disabled");vTaskDelay(pdMS_TO_TICKS(1000));continue;}
        if(!device_wifi_connected()){bank_state("waiting_wifi");vTaskDelay(pdMS_TO_TICKS(1000));continue;}
        const bool production=settings.bank_mode==BankMode::Production;
        std::string url=settings.mock_url;
        if(production){
            if(!settings.production_armed||!valid_bank_token(settings.bank_token)){bank_state("production_not_armed");vTaskDelay(pdMS_TO_TICKS(1000));continue;}
            url=production_period_url(settings.bank_token,std::time(nullptr));
            if(url.empty()){bank_state("waiting_clock");vTaskDelay(pdMS_TO_TICKS(1000));continue;}
        }
        if(!production&&!valid_mock_url(url)){bank_state("invalid_mock_url");vTaskDelay(pdMS_TO_TICKS(1000));continue;}
        BankResponse response;esp_http_client_config_t opts{};opts.url=url.c_str();opts.timeout_ms=8000;
        opts.event_handler=receive_bank;opts.user_data=&response;opts.disable_auto_redirect=true;
        if(production)opts.crt_bundle_attach=esp_crt_bundle_attach;
        // ESP-IDF's HTTP client includes the complete URL in some error logs.
        // Never emit those logs because the production URL contains a bearer token.
        esp_log_level_set("HTTP_CLIENT",ESP_LOG_NONE);esp_log_level_set("esp-tls",ESP_LOG_NONE);
        esp_http_client_handle_t client=esp_http_client_init(&opts);
        esp_err_t err=client?esp_http_client_perform(client):ESP_FAIL;
        int status=client?esp_http_client_get_status_code(client):0;
        if(client)esp_http_client_cleanup(client);
        std::vector<Donation> transactions;
        if(!device_bank_epoch_current(settings.bank_epoch))bank_state("settings_changed",status);
        else if(err!=ESP_OK||response.overflow)bank_state("request_failed",status);
        else if(status!=200)bank_state("http_error",status);
        else if(!parse_bank(response.body,transactions))bank_state("invalid_response",status);
        else {
            uint64_t checkpoint=0;bool baseline=false;
            bool saved=device_bank_progress(settings.bank_epoch,checkpoint,baseline);
            if(production&&!baseline){
                // Explicit production activation starts NOW; do not reward a week of history.
                for(const auto &d:transactions)checkpoint=std::max(checkpoint,d.id);
                saved=saved&&device_bank_checkpoint(settings.bank_epoch,checkpoint,true)==ESP_OK;
                {Guard g;last_id=checkpoint;}
                bank_state(saved?"production_baselined":"checkpoint_failed",status);
            }else{
                for(const auto &d:transactions){
                    if(d.id<=checkpoint)continue;
                    // Commit before triggering (at-most-once). A power cut can still lose the reward.
                    if(device_bank_checkpoint(settings.bank_epoch,d.id,true)!=ESP_OK){saved=false;break;}
                    checkpoint=d.id;
                    bool applied=device_bank_apply_if_current(settings.bank_epoch,[&](){Guard g;last_id=d.id;
                        if(d.amount>0){
                            std::snprintf(donor,sizeof(donor),"%s",d.donor.c_str());std::snprintf(message,sizeof(message),"%s",d.message.c_str());
                            engine.donation(config,now_ms());apply_outputs();
                        }
                    });
                    if(!applied){saved=false;break;}
                }
                bank_state(saved?(production?"ok_production":"ok_mock"):"checkpoint_failed",status);
            }
        }
        // Even mode/token changes cannot cause a rapid second bank request.
        vTaskDelay(pdMS_TO_TICKS(CONFIG_BETLEM_POLL_SECONDS*1000));
    }
}
extern "C" void app_main(){
    // Never silently erase NVS on schema/corruption errors.
    ESP_ERROR_CHECK(nvs_flash_init());lock=xSemaphoreCreateMutex();
    if(!lock)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    load_storage();init_outputs();board_io_init();device_settings_init();lighting_init();start_web();
    if(xTaskCreate(board_task,"board_status",3072,nullptr,3,nullptr)!=pdPASS)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    if(xTaskCreatePinnedToCore(relay_task,"relay",4096,nullptr,8,nullptr,1)!=pdPASS)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    if(xTaskCreatePinnedToCore(bank_task,"bank",8192,nullptr,4,nullptr,0)!=pdPASS)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
}
