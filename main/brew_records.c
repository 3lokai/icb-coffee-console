#include "brew_records.h"
#include "assets.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <inttypes.h>
#include <math.h>
#include "cJSON.h"

#define DIR_PATH ASSET_DIR "/brews"
#define TAG "brew_records"
typedef struct {
    const brew_t *brew;
    brew_record_summary_t summary;
    char notes[BREW_NOTES_LEN];
} job_t;
static QueueHandle_t queue;
static atomic_int status;
static portMUX_TYPE recent_lock = portMUX_INITIALIZER_UNLOCKED;
static brew_record_summary_t recent[BREW_RECENT_MAX];
static int recent_count;

void brew_record_id(char out[BREW_ID_LEN])
{
    uint32_t r[4];
    for (int i=0; i<4; ++i) r[i]=esp_random();
    snprintf(out, BREW_ID_LEN, "%08" PRIx32 "%08" PRIx32 "%08" PRIx32 "%08" PRIx32, r[0],r[1],r[2],r[3]);
}
static bool valid_id(const char *id)
{
    return strlen(id)==32 && strspn(id,"0123456789abcdef")==32;
}
static void remember(const brew_record_summary_t *s)
{
    portENTER_CRITICAL(&recent_lock);
    int at=0;
    while(at<recent_count && recent[at].completed_at>s->completed_at) ++at;
    for(int i=0;i<recent_count;++i) if(!strcmp(recent[i].id,s->id)) {
        recent[i]=*s; portEXIT_CRITICAL(&recent_lock); return;
    }
    if(at<BREW_RECENT_MAX) {
        if(recent_count<BREW_RECENT_MAX) ++recent_count;
        for(int i=recent_count-1;i>at;--i) recent[i]=recent[i-1];
        recent[at]=*s;
    }
    portEXIT_CRITICAL(&recent_lock);
}
int brew_records_recent(brew_record_summary_t *out,int capacity)
{
    if(!out || capacity<=0)return 0;
    portENTER_CRITICAL(&recent_lock);
    int n=recent_count<capacity?recent_count:capacity;
    memcpy(out,recent,n*sizeof(*out));
    portEXIT_CRITICAL(&recent_lock);
    return n;
}
// JSON header is one bounded line, followed by streaming arrays; no full DOM for the trace.
static bool write_record(FILE *f,const job_t *j)
{
    const brew_t *b=j->brew;
    const brew_record_summary_t *s=&j->summary;
    const recipe_t *r=b->r;
    cJSON *o=cJSON_CreateObject();
    if(!o)return false;
    bool ok=cJSON_AddNumberToObject(o,"schema",1)&&
        cJSON_AddStringToObject(o,"id",s->id)&&
        cJSON_AddNumberToObject(o,"completed_at",(double)s->completed_at)&&
        cJSON_AddStringToObject(o,"brewer",s->brewer)&&
        cJSON_AddStringToObject(o,"recipe",s->recipe)&&
        cJSON_AddNumberToObject(o,"dose_g",s->dose)&&
        (s->water_valid?cJSON_AddNumberToObject(o,"water_g",s->water):cJSON_AddNullToObject(o,"water_g"))&&
        cJSON_AddNumberToObject(o,"target_water_g",r->target_water)&&
        cJSON_AddNumberToObject(o,"duration_ms",s->duration_ms)&&
        cJSON_AddNumberToObject(o,"temperature_c",r->temperature)&&
        cJSON_AddStringToObject(o,"grind",r->grind)&&
        cJSON_AddStringToObject(o,"prepare",r->prepare)&&
        cJSON_AddStringToObject(o,"notes",j->notes)&&
        cJSON_AddNumberToObject(o,"trace_interval_ms",b->log.interval_ms)&&
        cJSON_AddStringToObject(o,"trace_columns","elapsed_ms,water_g,flow_gps");
    cJSON *ratings=ok?cJSON_AddObjectToObject(o,"ratings"):NULL;
    const char *names[]={"overall","sweetness","acidity","body"};
    for(int i=0;ratings&&i<4;++i) if(!cJSON_AddNumberToObject(ratings,names[i],s->ratings[i]))ok=false;
    if(!ratings)ok=false;
    char *header=ok?cJSON_PrintUnformatted(o):NULL;
    cJSON_Delete(o);
    if(!header)return false;
    ok=fprintf(f,"{\n\"meta\":%s,\n\"stages\":[",header)>=0;
    cJSON_free(header);
    for(int i=0;ok&&i<r->stage_count;++i) {
        const stage_t *st=&r->stages[i];
        cJSON *stage=cJSON_CreateObject();
        if(!stage) return false;
        bool made=cJSON_AddNumberToObject(stage,"type",st->type)&&
            cJSON_AddNumberToObject(stage,"start_condition",st->start)&&
            cJSON_AddNumberToObject(stage,"start_at_s",st->start_at_s)&&
            cJSON_AddNumberToObject(stage,"target_weight_g",st->target_weight)&&
            cJSON_AddNumberToObject(stage,"duration_s",st->duration_s)&&
            cJSON_AddNumberToObject(stage,"target_flow_gps",st->target_flow)&&
            cJSON_AddStringToObject(stage,"instructions",st->instructions)&&
            cJSON_AddNumberToObject(stage,"actual_start_ms",b->log.stage_start_ms[i])&&
            cJSON_AddNumberToObject(stage,"actual_end_ms",b->log.stage_end_ms[i]);
        char *line=made?cJSON_PrintUnformatted(stage):NULL;
        cJSON_Delete(stage);
        if(!line)return false;
        ok=fprintf(f,"%s%s",i?",":"",line)>=0;
        cJSON_free(line);
    }
    if(ok)ok=fprintf(f,"],\n\"trace\":[\n")>=0;
    for(int i=0;ok&&i<b->log.count;++i) {
        if(!isfinite(b->log.water_g[i])||!isfinite(b->log.flow_gps[i]))return false;
        ok=fprintf(f,"%s[%" PRIu32 ",%.3f,%.3f]",i?",\n":"",b->log.t_ms[i],(double)b->log.water_g[i],(double)b->log.flow_gps[i])>=0;
    }
    return ok&&fprintf(f,"\n]}\n")>=0&&!ferror(f);
}
static bool decode_summary(const char *line,brew_record_summary_t *s)
{
    const char *prefix="\"meta\":";
    size_t n=strlen(line);
    if(strncmp(line,prefix,strlen(prefix))||n<3)return false;
    // Header is written as a JSON member followed by comma and newline.
    if(n<3 || line[n-2]!=',' || line[n-1]!='\n')return false;
    const char *start=line+strlen(prefix);
    const char *end=NULL;
    cJSON *o=cJSON_ParseWithLengthOpts(start,n-strlen(prefix)-2,&end,0);
    if(!end || end!=line+n-2){cJSON_Delete(o);return false;}
    if(!cJSON_IsObject(o)){cJSON_Delete(o);return false;}
    memset(s,0,sizeof(*s));
    const cJSON *id=cJSON_GetObjectItemCaseSensitive(o,"id"),
      *brewer=cJSON_GetObjectItemCaseSensitive(o,"brewer"),*recipe=cJSON_GetObjectItemCaseSensitive(o,"recipe"),
      *date=cJSON_GetObjectItemCaseSensitive(o,"completed_at"),*dose=cJSON_GetObjectItemCaseSensitive(o,"dose_g"),
      *water=cJSON_GetObjectItemCaseSensitive(o,"water_g"),*duration=cJSON_GetObjectItemCaseSensitive(o,"duration_ms"),
      *ratings=cJSON_GetObjectItemCaseSensitive(o,"ratings"),*schema=cJSON_GetObjectItemCaseSensitive(o,"schema");
    bool ok=cJSON_IsNumber(schema)&&schema->valueint==1&&cJSON_IsString(id)&&valid_id(id->valuestring)&&
        cJSON_IsString(brewer)&&strlen(brewer->valuestring)<sizeof(s->brewer)&&
        cJSON_IsString(recipe)&&strlen(recipe->valuestring)<sizeof(s->recipe)&&
        cJSON_IsNumber(date)&&date->valuedouble>=0&&date->valuedouble<4102444800.0&&
        cJSON_IsNumber(dose)&&dose->valuedouble>=1&&dose->valuedouble<=100&&
        (cJSON_IsNull(water)||(cJSON_IsNumber(water)&&isfinite(water->valuedouble)))&&
        cJSON_IsNumber(duration)&&duration->valuedouble>=0&&duration->valuedouble<=UINT32_MAX&&
        cJSON_IsObject(ratings);
    if(ok){
        strcpy(s->id,id->valuestring);strcpy(s->brewer,brewer->valuestring);strcpy(s->recipe,recipe->valuestring);
        s->completed_at=(int64_t)date->valuedouble;s->dose=dose->valuedouble;s->water_valid=cJSON_IsNumber(water);s->water=s->water_valid?water->valuedouble:0;
        s->duration_ms=(uint32_t)duration->valuedouble;
        const char *names[]={"overall","sweetness","acidity","body"};
        for(int i=0;i<4;++i){const cJSON *v=cJSON_GetObjectItemCaseSensitive(ratings,names[i]);
            if(!cJSON_IsNumber(v)||v->valuedouble<0||v->valuedouble>5||v->valuedouble!=v->valueint){ok=false;break;}
            s->ratings[i]=(uint8_t)v->valueint;}
    }
    cJSON_Delete(o);return ok;
}
static bool read_summary(const char *path,brew_record_summary_t *s)
{
    FILE *f=fopen(path,"r");if(!f)return false;
    char line[3072];
    bool ok=fgets(line,sizeof(line),f)&&!strcmp(line,"{\n")&&fgets(line,sizeof(line),f)&&strchr(line,'\n')&&decode_summary(line,s);
    if(ok){ // Reject obviously interrupted records, including partial .json files.
        ok=fseek(f,-3,SEEK_END)==0&&fread(line,1,3,f)==3&&!memcmp(line,"]}\n",3);
    }
    fclose(f);return ok;
}
static bool ensure_dir(const char *path)
{
    if(mkdir(path,0755)==0)return true;
    if(errno!=EEXIST)return false;
    struct stat st;return stat(path,&st)==0&&S_ISDIR(st.st_mode);
}
static bool save_job(const job_t *j)
{
    if(!ensure_dir(ASSET_DIR)||!ensure_dir(DIR_PATH))return false;
    char path[160],part[168];
    snprintf(path,sizeof(path),DIR_PATH "/%s.json",j->summary.id);
    snprintf(part,sizeof(part),"%s.part",path);
    struct stat st;
    if(stat(path,&st)==0){ // Retry after uncertain completion; never replace an existing record.
        brew_record_summary_t old;
        return read_summary(path,&old)&&!strcmp(old.id,j->summary.id)&&
            !memcmp(old.ratings,j->summary.ratings,4);
    }
    unlink(part); // only the temporary file belonging to this job
    int fd=open(part,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0)return false;
    FILE *f=fdopen(fd,"w");
    if(!f){close(fd);unlink(part);return false;}
    bool ok=write_record(f,j);
    if(fflush(f)!=0||fsync(fd)!=0)ok=false;
    if(fclose(f)!=0)ok=false;
    if(ok)ok=rename(part,path)==0;
    if(!ok)unlink(part);
    return ok;
}
static void scan(void)
{
    DIR *d=opendir(DIR_PATH);if(!d)return;
    for(struct dirent *e;(e=readdir(d));){
        if(strlen(e->d_name)!=37||strcmp(e->d_name+32,".json"))continue;
        char path[160];snprintf(path,sizeof(path),DIR_PATH "/%.37s",e->d_name);
        brew_record_summary_t s;
        if(read_summary(path,&s)&&!strncmp(e->d_name,s.id,32))remember(&s);
        vTaskDelay(1);
    }
    closedir(d);
}
static void worker(void *arg)
{
    (void)arg;scan();
    job_t j;
    while(xQueueReceive(queue,&j,portMAX_DELAY)==pdTRUE){
        bool ok=save_job(&j);
        if(ok)remember(&j.summary);
        else ESP_LOGE(TAG,"Could not save brew %s",j.summary.id);
        atomic_store(&status,ok?RECORD_SAVED:RECORD_FAILED);
    }
}
void brew_records_start(void)
{
    queue=xQueueCreate(1,sizeof(job_t));
    if(!queue)return;
    if(xTaskCreate(worker,"brew_store",8192,NULL,3,NULL)!=pdPASS){vQueueDelete(queue);queue=NULL;}
}
bool brew_records_save(const brew_t *b,const char *id,int64_t completed_at,const uint8_t ratings[4],const char *notes)
{
    if(!ratings||!id||!queue||!b||b->phase!=BREW_DONE||!b->r||!valid_id(id)||atomic_load(&status)==RECORD_SAVING)return false;
    for(int i=0;i<4;++i)if(ratings[i]>5)return false;
    job_t j={.brew=b};
    strcpy(j.summary.id,id);
    strcpy(j.summary.recipe,b->r->name);strcpy(j.summary.brewer,b->r->brewer);
    j.summary.completed_at=completed_at;j.summary.dose=b->dose;j.summary.water=b->water_g;j.summary.water_valid=b->water_valid;
    j.summary.duration_ms=brew_elapsed_ms(b);
    memcpy(j.summary.ratings,ratings,4);
    snprintf(j.notes,sizeof(j.notes),"%s",notes?notes:"");
    atomic_store(&status,RECORD_SAVING);
    if(xQueueSend(queue,&j,0)!=pdTRUE){atomic_store(&status,RECORD_FAILED);return false;}
    return true;
}
record_status_t brew_records_status(void){return atomic_load(&status);}
