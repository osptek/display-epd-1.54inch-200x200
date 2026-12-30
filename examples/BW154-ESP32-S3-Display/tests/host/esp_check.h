#include <stdio.h>
#define ESP_RETURN_VOID_ON_ERROR(expr,tag,...) do { if((expr)!=0)return; }while(0)
#define ESP_LOGI(tag,...) do { (void)(tag); if(0)printf(__VA_ARGS__); } while(0)
#define ESP_LOGE ESP_LOGI
#define ESP_LOGW ESP_LOGI
#define ESP_RETURN_ON_ERROR(op,tag,...) do { int r_=(op); if (r_) { ESP_LOGE(tag,__VA_ARGS__); return r_; } }while(0)
#define ESP_RETURN_ON_FALSE(expr,err,tag,...) do { if (!(expr)) {ESP_LOGE(tag,__VA_ARGS__);return err;} }while(0)
