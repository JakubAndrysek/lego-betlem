#include "motor_core.h"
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
#include "driver/ledc.h"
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
static Config config;
static Sequencer engine;
static SemaphoreHandle_t lock;
static bool emergency_stop=false;
static char poll_state[64]="disabled", donor[80]="", message[160]="";
static uint64_t last_id=0;
static int poll_http_status=0;
static int64_t last_poll_ms=0;
static int64_t now_ms(){return esp_timer_get_time()/1000;}
class Guard { public: Guard(){xSemaphoreTake(lock,portMAX_DELAY);} ~Guard(){xSemaphoreGive(lock);} };
static esp_err_t save_blob(const char *key,const void *data,size_t size){
    nvs_handle_t h; esp_err_t e=nvs_open("betlem",NVS_READWRITE,&h); if(e!=ESP_OK)return e;
    e=nvs_set_blob(h,key,data,size); if(e==ESP_OK)e=nvs_commit(h); nvs_close(h);return e;
}
static void load_storage(){
    config=default_config(); nvs_handle_t h;
    if(nvs_open("betlem",NVS_READONLY,&h)!=ESP_OK)return;
    Config c{};size_t n=sizeof(c);
    if(nvs_get_blob(h,"config",&c,&n)==ESP_OK&&n==sizeof(c)&&valid_config(c))config=c;
    // Banking IDs now live in the settings identity namespace.
    nvs_close(h);
}
static void init_outputs(){
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
    ledc_timer_config_t timer{};timer.speed_mode=LEDC_LOW_SPEED_MODE;timer.duty_resolution=LEDC_TIMER_8_BIT;
    timer.timer_num=LEDC_TIMER_0;timer.freq_hz=CONFIG_BETLEM_PWM_HZ;timer.clk_cfg=LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    for(int i=0;i<MOTOR_COUNT;i++){
        gpio_set_level(gpio_num_t(MOTOR_PINS[i].in1),0);gpio_set_level(gpio_num_t(MOTOR_PINS[i].in2),0);
        ESP_ERROR_CHECK(gpio_set_direction(gpio_num_t(MOTOR_PINS[i].in1),GPIO_MODE_OUTPUT));
        ESP_ERROR_CHECK(gpio_set_direction(gpio_num_t(MOTOR_PINS[i].in2),GPIO_MODE_OUTPUT));
        ledc_channel_config_t ch{};ch.gpio_num=MOTOR_PINS[i].pwm;ch.speed_mode=LEDC_LOW_SPEED_MODE;
        ch.channel=ledc_channel_t(i);ch.timer_sel=LEDC_TIMER_0;ch.duty=0;
        ESP_ERROR_CHECK(ledc_channel_config(&ch));
    }
#else
    ESP_LOGW(TAG,"DRY RUN: GPIO motor outputs disabled");
#endif
}
static void apply_outputs(){
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
    static int old_dir[8]={},old_duty[8]={};
    for(int i=0;i<MOTOR_COUNT;i++){
        const auto &s=engine.motors[i];
        if(s.direction==old_dir[i]&&s.duty==old_duty[i])continue;
        // Disable bridge first; avoid changing direction under power.
        ESP_ERROR_CHECK(ledc_stop(LEDC_LOW_SPEED_MODE,ledc_channel_t(i),0));
        gpio_set_level(gpio_num_t(MOTOR_PINS[i].in1),0);gpio_set_level(gpio_num_t(MOTOR_PINS[i].in2),0);
        if(s.direction!=old_dir[i])esp_rom_delay_us(1000);
        gpio_set_level(gpio_num_t(MOTOR_PINS[i].in1),s.direction==1);
        gpio_set_level(gpio_num_t(MOTOR_PINS[i].in2),s.direction==2);
        if(s.duty>0){
            ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE,ledc_channel_t(i),s.duty));
            ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE,ledc_channel_t(i)));
        }
        old_dir[i]=s.direction;old_duty[i]=s.duty;
    }
#endif
}
static void motor_task(void*){
    TickType_t last=xTaskGetTickCount();
    while(true){ {Guard g;engine.tick(config,now_ms());apply_outputs();} vTaskDelayUntil(&last,pdMS_TO_TICKS(20)); }
}
static cJSON *config_json(){
    cJSON *root=cJSON_CreateObject(),*motors=cJSON_AddArrayToObject(root,"motors");
    cJSON_AddNumberToObject(root,"version",1);
    Guard g;
    for(int i=0;i<8;i++){
        const auto &m=config.motors[i];cJSON *j=cJSON_CreateObject();cJSON_AddItemToArray(motors,j);
        cJSON_AddNumberToObject(j,"id",i);cJSON_AddStringToObject(j,"name",m.name);
        cJSON_AddBoolToObject(j,"enabled",m.enabled);cJSON_AddBoolToObject(j,"needs_configuration",m.needs_configuration);
        cJSON *ph=cJSON_AddArrayToObject(j,"phases");
        for(const auto &p:m.phases){ cJSON *x=cJSON_CreateObject();cJSON_AddItemToArray(ph,x);
            cJSON_AddNumberToObject(x,"pause_s",p.pause_s);cJSON_AddNumberToObject(x,"speed",p.speed);
            cJSON_AddNumberToObject(x,"direction",p.direction);cJSON_AddNumberToObject(x,"duration_s",p.duration_s); }
    }return root;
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
static bool parse_config(cJSON *root,Config &c){
    int version=0;if(!integer(root,"version",1,1,version))return false;c.version=version;
    cJSON *all=cJSON_GetObjectItemCaseSensitive(root,"motors");if(!cJSON_IsArray(all)||cJSON_GetArraySize(all)!=8)return false;
    for(int i=0;i<8;i++){
        cJSON *j=cJSON_GetArrayItem(all,i);auto &m=c.motors[i];int id=0;
        cJSON *name=cJSON_GetObjectItemCaseSensitive(j,"name"),*en=cJSON_GetObjectItemCaseSensitive(j,"enabled"),*needs=cJSON_GetObjectItemCaseSensitive(j,"needs_configuration");
        if(!integer(j,"id",i,i,id)||!cJSON_IsString(name)||std::strlen(name->valuestring)>=sizeof(m.name)||!cJSON_IsBool(en)||!cJSON_IsBool(needs))return false;
        std::snprintf(m.name,sizeof(m.name),"%s",name->valuestring);m.enabled=cJSON_IsTrue(en);m.needs_configuration=cJSON_IsTrue(needs);
        cJSON *ph=cJSON_GetObjectItemCaseSensitive(j,"phases");if(!cJSON_IsArray(ph)||cJSON_GetArraySize(ph)!=2)return false;
        for(int p=0;p<2;p++){auto &v=m.phases[p];cJSON *x=cJSON_GetArrayItem(ph,p);
            if(!integer(x,"pause_s",0,99,v.pause_s)||!integer(x,"speed",0,99,v.speed)||!integer(x,"direction",0,2,v.direction)||!integer(x,"duration_s",0,99,v.duration_s))return false;}
    }return valid_config(c);
}
static esp_err_t get_config(httpd_req_t *r){if(!device_authorized(r))return ESP_OK;return json_reply(r,config_json());}
static esp_err_t put_config(httpd_req_t *r){
    if(!device_authorized(r,true))return ESP_OK;
    cJSON *j=read_json(r);Config next{};bool valid=j&&parse_config(j,next);cJSON_Delete(j);
    if(!valid)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid configuration");
    // NVS commit holds the state lock only while motors are already idle, so bank
    // cannot start a donation with the old configuration during this update.
    {Guard g;
        if(engine.running)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"stop motors before saving");
        if(save_blob("config",&next,sizeof(next))!=ESP_OK)return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"NVS commit failed");
        config=next;engine.stop();apply_outputs();
    }
    return json_reply(r,config_json());
}
static esp_err_t get_status(httpd_req_t *r){
    if(!device_authorized(r,false))return ESP_OK;
    cJSON *j=cJSON_CreateObject();
    {Guard g;
    cJSON_AddBoolToObject(j,"running",engine.running);cJSON_AddBoolToObject(j,"emergency_stop",emergency_stop);
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
    cJSON_AddBoolToObject(j,"dry_run",false);
#else
    cJSON_AddBoolToObject(j,"dry_run",true);
#endif
    cJSON_AddNumberToObject(j,"remaining_s",engine.running?std::max<int64_t>(0,(engine.stop_ms-now_ms()+999)/1000):0);
    cJSON_AddStringToObject(j,"bank_state",poll_state);cJSON_AddNumberToObject(j,"bank_http_status",poll_http_status);
    cJSON_AddNumberToObject(j,"last_poll_age_s",last_poll_ms?(now_ms()-last_poll_ms)/1000:-1);
    char id[24];std::snprintf(id,sizeof(id),"%llu",(unsigned long long)last_id);
    cJSON_AddStringToObject(j,"last_transaction_id",id);cJSON_AddStringToObject(j,"donor",donor);cJSON_AddStringToObject(j,"message",message);
    cJSON *motors=cJSON_AddArrayToObject(j,"motors");
    for(int i=0;i<8;i++){ const auto &s=engine.motors[i];cJSON *m=cJSON_CreateObject();cJSON_AddItemToArray(motors,m);
        cJSON_AddNumberToObject(m,"id",i);cJSON_AddNumberToObject(m,"stage",s.stage);cJSON_AddNumberToObject(m,"remaining_s",s.remaining_s);
        cJSON_AddNumberToObject(m,"direction",s.direction);cJSON_AddNumberToObject(m,"duty",s.duty); }
    }
    return json_reply(r,j);
}
static esp_err_t run(httpd_req_t *r){
    if(!device_authorized(r,true))return ESP_OK;
    cJSON *j=read_json(r);int seconds=0,motor_id=-1;bool ok=j&&integer(j,"duration_s",1,900,seconds);
    if(j&&cJSON_HasObjectItem(j,"motor_id"))ok=ok&&integer(j,"motor_id",0,7,motor_id);
    cJSON_Delete(j);
    if(!ok)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"duration_s must be 1..900");
    bool rejected=false;
    {Guard g;
        rejected=motor_id>=0&&(!config.motors[motor_id].enabled||config.motors[motor_id].needs_configuration||
            config.motors[motor_id].phases[0].direction==0||config.motors[motor_id].phases[0].duration_s==0||seconds>5);
        if(!rejected){
            emergency_stop=false;
            if(motor_id>=0)engine.start_test(config,motor_id,seconds,now_ms());
            else engine.start(config,seconds,now_ms());
            apply_outputs();
        }
    }
    if(rejected)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"test requires enabled motor, active first phase and duration <=5s");
    httpd_resp_set_type(r,"application/json");
    return httpd_resp_sendstr(r,"{\"ok\":true}");
}
static esp_err_t stop(httpd_req_t *r){
    if(!device_authorized(r,true))return ESP_OK;
    {Guard g;emergency_stop=true;engine.stop();apply_outputs();}return httpd_resp_sendstr(r,"{\"ok\":true}");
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
        {"/api/status",HTTP_GET,get_status,nullptr},{"/api/run",HTTP_POST,run,nullptr},{"/api/stop",HTTP_POST,stop,nullptr}};
    for(const auto &route:routes)ESP_ERROR_CHECK(httpd_register_uri_handler(server,&route));
    device_settings_register_routes(server);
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
                            if(!emergency_stop){int64_t now=now_ms();if(engine.running&&engine.selected_motor<0)engine.stop_ms=std::min(now+900000,engine.stop_ms+120000);else engine.start(config,120,now);}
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
    load_storage();init_outputs();device_settings_init();start_web();
    if(xTaskCreatePinnedToCore(motor_task,"motors",4096,nullptr,8,nullptr,1)!=pdPASS)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    if(xTaskCreatePinnedToCore(bank_task,"bank",8192,nullptr,4,nullptr,0)!=pdPASS)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
}
