#include "brew_ui.h"

#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "audio.h"
#include "brand.h"
#include "brew.h"
#include "bag_picker.h"
#include "bag_usage.h"
#include "brew_records.h"
#include "brewer_visuals.h"
#include "recipe_store.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "scale.h"

// Ritual UI: bounded 800x480 regions, one flow with optional scale.

static const char *TAG = "brew";
static brew_t *brew; // bounded weight/flow trace, in PSRAM
static lv_obj_t *home, *brewers, *recipes, *summary, *screen, *rail, *rail_empty, *mine, *mine_grid;
static lv_obj_t *rating_screen, *history_screen, *history_list, *save_button, *save_status, *discard_button, *notes_button, *notes_screen, *notes_input;
static uint8_t scores[4];
static lv_obj_t *rating_matrices[4];
static char record_id[BREW_ID_LEN], notes[BREW_NOTES_LEN];
static int64_t completed_at;
static bool unsaved, saving;
static bag_use_t use; // this brew's dose; bag_id "" without a bag
static char use_name[121];
static bool use_weighed, use_on;
static lv_obj_t *use_text, *use_button;
static void open_rating(void);
static void open_history(lv_event_t *e);
static lv_obj_t *cancel, *progress, *stage_count, *metric_caption, *recipe_caption;
static lv_obj_t *ready, *setup_values[4], *setup_error, *ready_scale, *bag_button;
static const recipe_t *original;
static recipe_t adjusted;
static float dose_value, water_value, temp_value;
static void go_to(lv_event_t *e);
static lv_obj_t *button(lv_obj_t *parent,const char *text,int w,int h,const lv_font_t *font);
static lv_obj_t *fixed_text(lv_obj_t *p,int x,int y,int w,int h,const lv_font_t *font,const char *text);
static lv_obj_t *fixed_button(lv_obj_t *p,int x,int y,int w,int h,const char *text,lv_event_cb_t cb,void *arg,bool outline);
static void open_ready(lv_event_t *e);
static lv_obj_t *title, *timer, *instr, *weight, *flow, *guide, *next, *primary, *primary_label;

static const char *names[STAGE_TYPE_COUNT] = {"Bloom", "Pour", "Wait", "Drawdown", "Action"};

static const char *event_name(brew_event_t ev)
{
    static const char *n[] = {"stage start", "approaching", "target reached", "flow high",
                              "scale lost", "scale back", "complete", "cancelled"};
    return n[ev];
}

static void on_event(brew_t *b, brew_event_t ev, void *ctx)
{
    (void)ctx;
    const stage_t *st = b->phase == BREW_RUNNING ? &b->r->stages[b->stage] : NULL;
    ESP_LOGI(TAG, "Event %s: stage %d t=%" PRIu32 " ms water=%.1f g flow=%.1f g/s", event_name(ev), b->stage,
             brew_elapsed_ms(b), (double)b->water_g, (double)b->flow_gps);
    switch (ev) {
    case EV_STAGE_START:
        audio_cue(st && (st->type == STAGE_POUR || st->type == STAGE_BLOOM) ? CUE_POUR : CUE_NEXT);
        break;
    case EV_APPROACHING: audio_cue(CUE_APPROACH); break;
    case EV_TARGET_REACHED: audio_cue(CUE_STOP); break;
    case EV_FLOW_HIGH: audio_cue(CUE_FLOW_HIGH); break;
    case EV_SCALE_LOST: audio_cue(CUE_SCALE_LOST); break;
    case EV_SCALE_BACK: audio_cue(CUE_SCALE_BACK); break;
    case EV_COMPLETE: audio_cue(CUE_DONE); break;
    case EV_CANCELLED: break;
    }
    if (ev == EV_COMPLETE) {
        brew_record_id(record_id);
        time_t now=time(NULL);
        completed_at=now>=1735689600 ? (int64_t)now : 0;
        memset(scores,0,sizeof(scores));
        notes[0]=0;
        unsaved=true;
        memset(&use,0,sizeof(use));use_on=false;
        snprintf(use.bag_id,sizeof(use.bag_id),"%s",bag_picker_id());
        if(use.bag_id[0]){
            bag_usage_event_id(record_id,use.event_id);
            use.dose_g=b->dose;use.brewed_at=completed_at;
            snprintf(use_name,sizeof(use_name),"%s",bag_picker_label());
            use_weighed=bag_picker_weighed();
            use_on=use_weighed&&usage_store_put(&use); // saved now: a power cut on the end screen must not lose it
        }
    }
    if (ev == EV_COMPLETE || ev == EV_CANCELLED) {
        // The brew log on serial: a recorded trace for test/brew_test.c and a check on the graph.
        const brew_log_t *l = &b->log;
        ESP_LOGI(TAG, "Log: %d samples every %" PRIu32 " ms", l->count, l->interval_ms);
        for (int i = 0; i < b->r->stage_count; ++i)
            ESP_LOGI(TAG, "stage,%d,%" PRIu32 ",%" PRIu32, i, l->stage_start_ms[i], l->stage_end_ms[i]);
        for (int i = 0; i < l->count; ++i) ESP_LOGI(TAG, "trace,%" PRIu32 ",%.1f", l->t_ms[i], (double)l->water_g[i]);
    }
}

static void stage_text(const stage_t *st, char *out, size_t size)
{
    switch (st->type) {
    case STAGE_BLOOM:
    case STAGE_POUR: snprintf(out, size, "%s to %.0f g", names[st->type], (double)st->target_weight); break;
    case STAGE_WAIT: snprintf(out, size, "Wait %u s", st->duration_s); break;
    case STAGE_ACTION: snprintf(out, size, "%s", st->instructions); break;
    default: snprintf(out, size, "%s", names[st->type]); break;
    }
}

// Only touch labels whose text changed: every set redraws, and redrawing all of them at
// 20 Hz kept the LVGL task busy enough to starve other display-lock users.
static void set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

static void show(lv_obj_t *obj, bool on)
{
    if (on == lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) lv_obj_set_flag(obj, LV_OBJ_FLAG_HIDDEN, !on);
}

static void set_primary(const char *text, bool enabled)
{
    show(primary, text != NULL);
    if (!text) return;
    set_text(primary_label, text);
    if (enabled == lv_obj_has_state(primary, LV_STATE_DISABLED)) lv_obj_set_state(primary, LV_STATE_DISABLED, !enabled);
}

static void render(const scale_state_t *s)
{
    (void)s;
    const recipe_t *r=brew->r;
    char text[160];
    uint32_t secs=brew_elapsed_ms(brew)/1000;
    snprintf(text,sizeof(text),"%02" PRIu32 ":%02" PRIu32,secs/60,secs%60);
    set_text(timer,text);
    if(brew->phase==BREW_DONE){
        set_text(title,"Brew complete");
        set_text(instr,"Enjoy your coffee.");
        set_text(stage_count,"All stages complete");
        set_text(metric_caption,brew->water_valid?"Measured water":"Planned water");
        snprintf(text,sizeof(text),"%.1f g",(double)(brew->water_valid?brew->water_g:r->target_water));
        set_text(weight,text);set_text(flow,"");set_text(guide,"");set_text(next,"");
        lv_bar_set_value(progress,100,LV_ANIM_OFF);show(cancel,false);
        set_primary("Rate brew",true);return;
    }
    if(brew->phase!=BREW_RUNNING)return;
    show(cancel,true);
    const stage_t *st=&r->stages[brew->stage];
    bool pour=st->type==STAGE_POUR||st->type==STAGE_BLOOM;
    snprintf(text,sizeof(text),"Stage %d / %d",brew->stage+1,r->stage_count);set_text(stage_count,text);
    float fraction=0;
    int64_t elapsed=brew->stage_active?(brew->now_ms-brew->stage_start_ms)/1000:0;
    if(brew->stage_active&&pour&&brew->live&&st->target_weight>brew->stage_start_water)
        fraction=(brew->water_g-brew->stage_start_water)/(st->target_weight-brew->stage_start_water);
    else if(brew->stage_active&&st->type==STAGE_WAIT&&st->duration_s)
        fraction=(float)elapsed/st->duration_s;
    fraction=fminf(1,fmaxf(0,fraction));
    lv_bar_set_value(progress,(int)((brew->stage+fraction)*100/r->stage_count),LV_ANIM_OFF);
    if(!brew->stage_active){
        if(st->start==START_AT_TIME)snprintf(text,sizeof(text),"Starts at %u:%02u",st->start_at_s/60,st->start_at_s%60);
        else snprintf(text,sizeof(text),"Ready for next step");
    }else if(pour)snprintf(text,sizeof(text),"%s to %.1f g",names[st->type],(double)st->target_weight);
    else snprintf(text,sizeof(text),"%s",st->type==STAGE_ACTION?"Your next action":names[st->type]);
    set_text(title,text);
    // Numeric weights in free-text instructions refer to the original recipe.
    // Use the scaled structured target as the only weight instruction when adjusted.
    bool changed=original&&fabsf(original->target_water-r->target_water)>0.05f;
    set_text(instr,pour&&changed?"Use the cumulative water target above.":st->instructions);
    float target=0;
    for(int k=0;k<=brew->stage;++k)
        if(r->stages[k].type==STAGE_POUR||r->stages[k].type==STAGE_BLOOM)target=r->stages[k].target_weight;
    set_text(metric_caption,brew->live?"Live water weight":pour?"Planned water target":"Water so far");
    if(brew->live)snprintf(text,sizeof(text),"%.1f g",(double)brew->water_g);
    else snprintf(text,sizeof(text),"%.1f g",(double)target);
    set_text(weight,text);
    if(st->type==STAGE_WAIT&&brew->stage_active)
        snprintf(text,sizeof(text),"%lld s remaining",(long long)(elapsed<st->duration_s?st->duration_s-elapsed:0));
    else if(pour&&brew->live)snprintf(text,sizeof(text),"%.1f g/s  |  %.1f g left",(double)brew->flow_gps,(double)fmaxf(0,target-brew->water_g));
    else if(st->type==STAGE_DRAWDOWN&&st->duration_s)snprintf(text,sizeof(text),"%lld / %u s",(long long)elapsed,st->duration_s);
    else text[0]=0;
    set_text(flow,text);
    set_text(guide,!brew->live?(brew->manual_start?"Manual progression - no scale baseline":"Scale unavailable - confirm pours manually"):brew->flow_high?"Slow down":pour&&brew->approaching?"Approaching target":"Scale connected");
    if(brew->stage+1<r->stage_count){char what[80];stage_text(&r->stages[brew->stage+1],what,sizeof(what));snprintf(text,sizeof(text),"Next: %s",what);}
    else snprintf(text,sizeof(text),"Final stage");
    set_text(next,text);
    if(!brew->stage_active)set_primary(st->start==START_MANUAL?"Start step":NULL,true);
    else if(st->type==STAGE_ACTION||st->type==STAGE_DRAWDOWN||(pour&&!brew->live))set_primary("Done",true);
    else set_primary(NULL,true);
}
 
bool brew_ui_busy(void)
{
    return brew && (brew->phase == BREW_DOSE || brew->phase == BREW_RUNNING);
}

bool brew_ui_unsaved(void)
{
    return unsaved || saving;
}

// LVGL timer: the brew runs in the LVGL task. 50 ms keeps up with the scale's ~14 Hz.
static void update(lv_timer_t *t)
{
    (void)t;
    if(lv_screen_active()==ready){scale_state_t s;scale_get(&s);set_text(ready_scale,s.live?"Scale connected - weight advances automatically":"No scale - tap Done after each pour");return;}
    if (lv_screen_active() != screen) return;
    scale_state_t s;
    scale_get(&s);
    brew_reading_t rd = {s.grams, s.flow_gps, s.stable, s.live};
    brew_tick(brew, esp_timer_get_time() / 1000, &rd);
    render(&s);
}

static void primary_clicked(lv_event_t *e)
{
    (void)e;
    if (brew->phase == BREW_DONE) {if(!saving)open_rating();}
    else {
        // Refresh before confirming so a stale manual button cannot skip a live pour.
        scale_state_t s;scale_get(&s);brew_reading_t rd={s.grams,s.flow_gps,s.stable,s.live};
        int stage=brew->stage;bool active=brew->stage_active;
        brew_tick(brew,esp_timer_get_time()/1000,&rd);
        if(brew->phase==BREW_RUNNING&&brew->stage==stage&&brew->stage_active==active)brew_confirm(brew);
        render(&s);
    }
}

static void cancel_held(lv_event_t *e)
{
    (void)e;
    if (unsaved) { open_rating(); return; }
    brew_cancel(brew);
    lv_screen_load(home);
}

static void refresh_setup(void)
{
    char v[48];
    snprintf(v,sizeof(v),"%.1f g",(double)dose_value);set_text(setup_values[0],v);
    snprintf(v,sizeof(v),"%.0f g",(double)water_value);set_text(setup_values[1],v);
    snprintf(v,sizeof(v),"1:%.1f",(double)(water_value/dose_value));set_text(setup_values[2],v);
    snprintf(v,sizeof(v),"%.0f C",(double)temp_value);set_text(setup_values[3],v);
    const char *err=recipe_adjust(&adjusted,original,dose_value,water_value,temp_value);
    set_text(setup_error,err?err:"Pour targets scale with water. Timing stays unchanged.");
}
static void adjust_value(lv_event_t *e)
{
    int id=(int)(intptr_t)lv_event_get_user_data(e);
    float sign=id%2?1:-1;
    switch(id/2){
    case 0:{float ratio=water_value/dose_value;dose_value=fminf(100,fmaxf(1,dose_value+sign*.5f));water_value=fminf(1000,fmaxf(10,roundf(dose_value*ratio)));break;}
    case 1:water_value=fminf(1000,fmaxf(10,water_value+sign*5));break;
    case 2:water_value=fminf(1000,fmaxf(10,roundf(dose_value*fmaxf(1,water_value/dose_value+sign*.5f))));break;
    default:temp_value=fminf(100,fmaxf(0,temp_value+sign));break;
    }
    refresh_setup();
}
static void start_clicked(lv_event_t *e)
{
    (void)e;
    if(unsaved||saving){open_rating();return;}
    if(brew_begin(brew,&adjusted,on_event,NULL))return;
    scale_state_t s;scale_get(&s);
    brew_reading_t rd={s.grams,s.flow_gps,s.stable,s.live};
    brew_tick(brew,esp_timer_get_time()/1000,&rd);
    brew_start(brew);
    lv_label_set_text(recipe_caption,adjusted.name);
    render(&s);lv_screen_load(screen);
}
static void bag_changed(void)
{
    if(!bag_button)return;
    lv_obj_t *l=lv_obj_get_child(bag_button,0);
    lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_set_width(l,120);lv_label_set_text(l,bag_picker_label());
}
static void choose_bag(lv_event_t *e){(void)e;bag_picker_open(ready,bag_changed);}
static void open_ready(lv_event_t *e)
{
    (void)e;
    const char *err=recipe_adjust(&adjusted,original,dose_value,water_value,temp_value);
    if(err){set_text(setup_error,err);return;}
    lv_obj_clean(ready);
    fixed_button(ready,20,36,136,54,"Back",go_to,summary,true);
    fixed_text(ready,172,40,456,48,&icb_title_36,"Prepare your brew");
    bag_button=fixed_button(ready,640,36,140,54,"",choose_bag,NULL,true);bag_changed();
    char buf[160];
    snprintf(buf,sizeof(buf),"%.1f g coffee  /  %.0f g water  /  %.0f C",(double)adjusted.dose,(double)adjusted.target_water,(double)adjusted.temperature);
    fixed_text(ready,24,104,752,34,&icb_ui_28,buf);
    fixed_text(ready,24,150,752,80,&icb_small_20,adjusted.prepare[0]?adjusted.prepare:"Prepare the brewer and filter.");
    snprintf(buf,sizeof(buf),"Grind: %s. Add grounds and place brewer on scale if using one.",adjusted.grind);
    fixed_text(ready,24,242,752,76,&icb_small_20,buf);
    ready_scale=fixed_text(ready,24,332,752,42,&icb_small_20,"Checking scale...");
    fixed_button(ready,240,400,320,64,"Start brewing",start_clicked,NULL,false);
    lv_screen_load(ready);
}
static void recipe_clicked(lv_event_t *e)
{
    original=lv_event_get_user_data(e);
    bag_picker_clear(); // a bag is chosen explicitly for each brew
    dose_value=original->dose;water_value=original->target_water;temp_value=original->temperature;
    lv_obj_clean(summary);
    fixed_button(summary,20,36,136,54,"Back",go_to,recipes,true);
    fixed_text(summary,172,40,456,48,&icb_title_36,"Make it yours");
    fixed_text(summary,24,98,752,30,&icb_small_20,original->name);
    const char *names[]={"Coffee dose","Water","Ratio","Temperature"};
    for(int i=0;i<4;++i){
        int x=24+(i%2)*382,y=136+(i/2)*112;
        lv_obj_t *card=lv_obj_create(summary);lv_obj_remove_style_all(card);lv_obj_set_pos(card,x,y);lv_obj_set_size(card,370,104);
        lv_obj_set_style_bg_color(card,lv_color_hex(C_SURFACE),0);lv_obj_set_style_bg_opa(card,LV_OPA_COVER,0);lv_obj_set_style_radius(card,12,0);
        lv_obj_remove_flag(card,LV_OBJ_FLAG_SCROLLABLE);
        fixed_text(card,8,6,354,27,&icb_small_20,names[i]);
        lv_obj_t *minus=fixed_button(card,8,36,60,60,"-",adjust_value,(void *)(intptr_t)(i*2),true);
        lv_obj_t *plus=fixed_button(card,302,36,60,60,"+",adjust_value,(void *)(intptr_t)(i*2+1),true);
        lv_obj_add_event_cb(minus,adjust_value,LV_EVENT_LONG_PRESSED_REPEAT,(void *)(intptr_t)(i*2));
        lv_obj_add_event_cb(plus,adjust_value,LV_EVENT_LONG_PRESSED_REPEAT,(void *)(intptr_t)(i*2+1));
        setup_values[i]=fixed_text(card,76,36,218,60,&icb_ui_48,"");
    }
    setup_error=fixed_text(summary,24,366,752,28,&icb_small_20,"");
    fixed_button(summary,240,400,320,64,"Prepare brew",open_ready,NULL,false);
    refresh_setup();lv_screen_load(summary);
}

// Recipes for one brewer, rebuilt on each visit.
static void brewer_clicked(lv_event_t *e)
{
    const char *brewer = lv_event_get_user_data(e);
    lv_obj_clean(recipes);
    lv_obj_t *back = button(recipes, "Back", 150, 64, NULL);
    brand_outline(back);
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 16, 16);
    lv_obj_add_event_cb(back, go_to, LV_EVENT_CLICKED, brewers);
    lv_obj_t *head = lv_label_create(recipes);
    lv_obj_set_style_text_font(head, &icb_title_36, 0);
    lv_label_set_text(head, brewer);
    lv_obj_set_width(head,430);lv_label_set_long_mode(head,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(head,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 34);
    const brewer_visual_t *v = brewer_visual(brewer);
    lv_obj_t *im = brewer_picture(recipes, brewer, 144);
    if (im) lv_obj_align(im, LV_ALIGN_TOP_LEFT, 32, 120);
    if (v) {
        lv_obj_t *sub = lv_label_create(recipes);
        lv_label_set_text(sub, v->subtitle);
        lv_obj_set_width(sub,204);lv_label_set_long_mode(sub,LV_LABEL_LONG_WRAP);
        lv_obj_align(sub, LV_ALIGN_TOP_LEFT, 27, 285);
    }
    lv_obj_t *list = lv_obj_create(recipes);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 510, 350);
    lv_obj_align(list, LV_ALIGN_TOP_RIGHT, -20, 108);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 12, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    for (int i = 0; i < recipes_count(); ++i) {
        const recipe_t *r = recipes_get(i);
        if (strcmp(r->brewer, brewer)) continue;
        lv_obj_t *b = button(list, r->name, 490, 105, NULL);
        brand_card(b);
        lv_obj_t *name=lv_obj_get_child(b,0);lv_obj_set_width(name,440);lv_label_set_long_mode(name,LV_LABEL_LONG_DOT);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 10, 0);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_t *detail = lv_label_create(b);
        lv_obj_set_style_text_font(detail, &icb_small_20, 0);
        lv_obj_set_style_text_color(detail, lv_color_hex(C_MUTED), 0);
        lv_label_set_text_fmt(detail, "%d g : %d g   %d C", (int)(r->dose + 0.5f), (int)(r->target_water + 0.5f),
                              (int)(r->temperature + 0.5f));
        lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 10, 0);
        lv_obj_add_event_cb(b, recipe_clicked, LV_EVENT_CLICKED, (void *)r);
    }
    lv_screen_load(recipes);
}

static void go_to(lv_event_t *e)
{
    lv_screen_load(lv_event_get_user_data(e));
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, int w, int h, const lv_font_t *font)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_t *label = lv_label_create(b);
    if (font) lv_obj_set_style_text_font(label, font, 0);
    lv_label_set_text(label, text);
    lv_obj_set_width(label,w-20);lv_label_set_long_mode(label,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_center(label);
    return b;
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_align_t align, int x, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_align(l, align, x, y);
    return l;
}

static lv_obj_t *new_screen(void)
{
    lv_obj_t *p=lv_obj_create(NULL);
    lv_obj_set_style_pad_all(p,0,0);lv_obj_remove_flag(p,LV_OBJ_FLAG_SCROLLABLE);
    return p;
}
static lv_obj_t *fixed_text(lv_obj_t *p,int x,int y,int w,int h,const lv_font_t *font,const char *text)
{
    lv_obj_t *l=lv_label_create(p);lv_obj_set_pos(l,x,y);lv_obj_set_size(l,w,h);
    lv_obj_set_style_text_font(l,font,0);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
    lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);lv_label_set_text(l,text);return l;
}
static lv_obj_t *fixed_button(lv_obj_t *p,int x,int y,int w,int h,const char *text,lv_event_cb_t cb,void *arg,bool outline)
{
    lv_obj_t *b=button(p,text,w,h,&icb_small_20);
    if(outline)brand_outline(b);
    lv_obj_set_pos(b,x,y);
    if(cb)lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,arg);
    return b;
}

// Ratings are optional. Save commits the complete trace; an explicit hold discards it.
static void rating_changed(lv_event_t *e)
{
    if(saving)return;
    lv_obj_t *m=lv_event_get_target(e);
    unsigned row=(unsigned)(uintptr_t)lv_event_get_user_data(e);
    uint32_t selected=lv_buttonmatrix_get_selected_button(m);
    if(row<4&&selected<6)scores[row]=(uint8_t)selected;
}
static void notes_done(lv_event_t *e)
{
    (void)e;
    snprintf(notes,sizeof(notes),"%s",lv_textarea_get_text(notes_input));
    lv_screen_load(rating_screen);
}
static void notes_cancel(lv_event_t *e)
{
    (void)e;
    lv_screen_load(rating_screen);
}
static void edit_notes(lv_event_t *e)
{
    (void)e;
    if(saving)return;
    lv_textarea_set_text(notes_input,notes);
    lv_screen_load(notes_screen);
}
static void refresh_use(void)
{
    char buf[176];
    if(!use_weighed)snprintf(buf,sizeof(buf),"Nothing deducted: no weight set for %s in ICB",use_name);
    else if(use_on)snprintf(buf,sizeof(buf),"Deducting %.1f g from %s",(double)use.dose_g,use_name);
    else snprintf(buf,sizeof(buf),"Not deducting from %s",use_name);
    lv_label_set_text(use_text,buf);
    if(use_weighed)lv_label_set_text(lv_obj_get_child(use_button,0),use_on?"Don't deduct":"Deduct dose");
}
static void use_clicked(lv_event_t *e)
{
    (void)e;
    if(saving||!unsaved)return;
    if(use_on){usage_store_drop(use.event_id);use_on=false;}
    else use_on=usage_store_put(&use);
    refresh_use();
}
static void save_clicked(lv_event_t *e)
{
    (void)e;
    if(!unsaved||saving)return;
    if(!brew_records_save(brew,record_id,completed_at,scores,notes)){
        set_text(save_status,"Cannot save. Check SD card and retry.");
        return;
    }
    saving=true;
    for(int i=0;i<4;++i)lv_obj_add_state(rating_matrices[i],LV_STATE_DISABLED);
    lv_obj_add_state(save_button,LV_STATE_DISABLED);
    lv_obj_add_state(discard_button,LV_STATE_DISABLED);
    lv_obj_add_state(notes_button,LV_STATE_DISABLED);
    set_text(save_status,"Saving brew and trace...");
}
static void discard_held(lv_event_t *e)
{
    (void)e;
    if(saving)return;
    unsaved=false;usage_store_release();
    lv_screen_load(home);
}
static void record_tick(lv_timer_t *t)
{
    (void)t;
    if(!saving)return;
    record_status_t st=brew_records_status();
    if(st==RECORD_SAVING)return;
    saving=false;
    for(int i=0;i<4;++i)lv_obj_remove_state(rating_matrices[i],LV_STATE_DISABLED);
    lv_obj_remove_state(save_button,LV_STATE_DISABLED);
    lv_obj_remove_state(discard_button,LV_STATE_DISABLED);
    lv_obj_remove_state(notes_button,LV_STATE_DISABLED);
    if(st==RECORD_SAVED){
        unsaved=false;usage_store_release();
        open_history(NULL);
    }else set_text(save_status,"Save failed. Check SD card and retry.");
}
static void open_rating(void)
{
    lv_obj_clean(rating_screen);
    fixed_text(rating_screen,24,34,752,44,&icb_title_36,"How was your brew?");
    lv_obj_t *detail=fixed_text(rating_screen,24,82,752,26,&icb_small_20,"");
    char buf[112];
    snprintf(buf,sizeof(buf),"%s | %.1f g coffee / %.1f g %s",brew->r->brewer,(double)brew->dose,(double)(brew->water_valid?brew->water_g:brew->r->target_water),brew->water_valid?"water":"planned");
    lv_label_set_text(detail,buf);
    const char *names[]={"Overall","Sweetness","Acidity","Body"};
    static const char *const map[]={"-","1","2","3","4","5",""};
    bool bag=use.bag_id[0];int step=bag?50:60; // rows move up to make room for the bag line
    for(int i=0;i<4;++i){
        lv_obj_t *l=fixed_text(rating_screen,24,(bag?118:125)+i*step,210,36,&icb_ui_28,"");
        lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_LEFT,0);
        lv_label_set_text(l,names[i]);
        lv_obj_t *m=lv_buttonmatrix_create(rating_screen);
        rating_matrices[i]=m;
        lv_buttonmatrix_set_map(m,map);
        lv_buttonmatrix_set_button_ctrl_all(m,LV_BUTTONMATRIX_CTRL_CHECKABLE);
        lv_buttonmatrix_set_one_checked(m,true);
        lv_buttonmatrix_set_button_ctrl(m,scores[i],LV_BUTTONMATRIX_CTRL_CHECKED);
        lv_obj_set_size(m,510,step-6);
        lv_obj_set_pos(m,266,(bag?112:116)+i*step);
        lv_obj_set_style_pad_all(m,0,0);
        lv_obj_set_style_pad_gap(m,3,0);
        lv_obj_set_style_text_font(m,&icb_ui_28,LV_PART_ITEMS);
        lv_obj_set_style_bg_color(m,lv_color_hex(C_SURFACE),LV_PART_ITEMS);
        lv_obj_set_style_bg_color(m,lv_color_hex(C_ACCENT),LV_PART_ITEMS|LV_STATE_CHECKED);
        lv_obj_set_style_text_color(m,lv_color_hex(C_GROUND),LV_PART_ITEMS|LV_STATE_CHECKED);
        lv_obj_add_event_cb(m,rating_changed,LV_EVENT_VALUE_CHANGED,(void *)(uintptr_t)i);
    }
    if(bag){
        use_text=fixed_text(rating_screen,24,328,use_weighed?540:752,30,&icb_small_20,"");
        lv_label_set_long_mode(use_text,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(use_text,LV_TEXT_ALIGN_LEFT,0);
        if(use_weighed)use_button=fixed_button(rating_screen,580,314,196,52,"",use_clicked,NULL,true);
        refresh_use();
    }
    save_status=fixed_text(rating_screen,24,bag?370:360,752,bag?26:30,&icb_small_20,"");
    lv_label_set_text(save_status,"Ratings optional. '-' means not rated.");
    notes_button=button(rating_screen,"Notes",175,64,NULL);
    brand_outline(notes_button);
    lv_obj_align(notes_button,LV_ALIGN_BOTTOM_LEFT,20,-18);
    lv_obj_add_event_cb(notes_button,edit_notes,LV_EVENT_CLICKED,NULL);
    discard_button=button(rating_screen,"Hold to discard",245,64,&icb_small_20);
    brand_outline(discard_button);
    lv_obj_align(discard_button,LV_ALIGN_BOTTOM_MID,0,-18);
    lv_obj_add_event_cb(discard_button,discard_held,LV_EVENT_LONG_PRESSED,NULL);
    save_button=button(rating_screen,"Save brew",200,64,NULL);
    lv_obj_align(save_button,LV_ALIGN_BOTTOM_RIGHT,-20,-18);
    lv_obj_add_event_cb(save_button,save_clicked,LV_EVENT_CLICKED,NULL);
    lv_screen_load(rating_screen);
}
static void open_history(lv_event_t *e)
{
    (void)e;
    lv_obj_clean(history_list);
    static brew_record_summary_t entries[BREW_RECENT_MAX];
    int n=brew_records_recent(entries,BREW_RECENT_MAX);
    if(!n){
        lv_obj_t *l=lv_label_create(history_list);
        lv_label_set_text(l,"No saved brews found on the SD card.");
    }
    for(int i=0;i<n;++i){
        brew_record_summary_t *r=&entries[i];
        lv_obj_t *card=lv_obj_create(history_list);
        lv_obj_set_size(card,740,122);
        lv_obj_remove_flag(card,LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(card,lv_color_hex(C_SURFACE),0);
        lv_obj_set_style_border_color(card,lv_color_hex(C_HAIRLINE),0);
        lv_obj_set_style_radius(card,12,0);
        lv_obj_set_style_pad_all(card,14,0); // theme padding left too little room for three lines
        lv_obj_t *l=fixed_text(card,0,0,700,36,&icb_ui_28,"");
        lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_LEFT,0);
        char buf[112];
        snprintf(buf,sizeof(buf),"%s / %s",r->brewer,r->recipe);
        lv_label_set_text(l,buf);
        l=label(card,&icb_small_20,LV_ALIGN_TOP_LEFT,0,40);
        char water[24];if(r->water_valid)snprintf(water,sizeof(water),"%.1f g",(double)r->water);else snprintf(water,sizeof(water),"unmeasured");
        snprintf(buf,sizeof(buf),"%.1f g / %s | %lu:%02lu | Overall %s",
            (double)r->dose,water,(unsigned long)(r->duration_ms/60000),
            (unsigned long)(r->duration_ms/1000%60),r->ratings[0]?(const char*[]){"-","1/5","2/5","3/5","4/5","5/5"}[r->ratings[0]]:"-");
        lv_label_set_text(l,buf);
        l=label(card,&icb_small_20,LV_ALIGN_BOTTOM_LEFT,0,0);
        lv_obj_set_style_text_color(l,lv_color_hex(C_MUTED),0);
        time_t when=(time_t)r->completed_at;struct tm tm;
        if(when&&localtime_r(&when,&tm))strftime(buf,sizeof(buf),"%d %b %Y  %H:%M",&tm);
        else snprintf(buf,sizeof(buf),"Date unavailable");
        lv_label_set_text(l,buf);
    }
    lv_screen_load(history_screen);
}
static void build_records_ui(void)
{
    rating_screen=new_screen();
    history_screen=new_screen();
    notes_screen=new_screen();
    lv_obj_t *back=button(history_screen,"Back",150,64,NULL);
    brand_outline(back);lv_obj_align(back,LV_ALIGN_TOP_LEFT,16,16);
    lv_obj_add_event_cb(back,go_to,LV_EVENT_CLICKED,home);
    lv_label_set_text(label(history_screen,&icb_title_36,LV_ALIGN_TOP_MID,0,34),"Recent brews");
    history_list=lv_obj_create(history_screen);
    lv_obj_remove_style_all(history_list);
    lv_obj_set_size(history_list,760,370);
    lv_obj_align(history_list,LV_ALIGN_BOTTOM_MID,0,-12);
    lv_obj_set_flex_flow(history_list,LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(history_list,10,0);
    lv_obj_set_scroll_dir(history_list,LV_DIR_VER);

    fixed_text(notes_screen,180,40,440,44,&icb_title_36,"Tasting notes");
    lv_obj_t *cancel=button(notes_screen,"Cancel",150,64,NULL);
    brand_outline(cancel);lv_obj_align(cancel,LV_ALIGN_TOP_LEFT,16,34);
    lv_obj_add_event_cb(cancel,notes_cancel,LV_EVENT_CLICKED,NULL);
    lv_obj_t *done=button(notes_screen,"Done",150,64,NULL);
    lv_obj_align(done,LV_ALIGN_TOP_RIGHT,-16,34);
    lv_obj_add_event_cb(done,notes_done,LV_EVENT_CLICKED,NULL);
    notes_input=lv_textarea_create(notes_screen);
    lv_obj_set_size(notes_input,768,104);
    lv_obj_align(notes_input,LV_ALIGN_TOP_MID,0,108);
    lv_textarea_set_max_length(notes_input,BREW_NOTES_LEN-1);
    lv_obj_add_state(notes_input,LV_STATE_FOCUSED); // shows the cursor
    brand_keyboard(notes_screen,notes_input,262);
    lv_timer_create(record_tick,200,NULL);
}

// Each brewer that has a recipe, once, in recipe order.
static const char *nth_brewer(int i)
{
    const char *brewer = recipes_get(i)->brewer;
    for (int k = 0; k < i; ++k)
        if (!strcmp(recipes_get(k)->brewer, brewer)) return NULL;
    return brewer;
}

// The picker shows only owned brewers; rebuilt on each visit so Settings changes apply at once.
static void open_brewers(lv_event_t *e)
{
    (void)e;
    if(unsaved||saving){if(!saving)open_rating();return;}
    lv_obj_clean(rail);
    int shown = 0;
    for (int i = 0; i < recipes_count(); ++i) {
        const char *brewer = nth_brewer(i);
        if (brewer == NULL || !brewer_owned(brewer)) continue;
        ++shown;
        lv_obj_t *b = button(rail, brewer, 232, 284, NULL);
        brand_card(b);
        lv_obj_t *name = lv_obj_get_child(b, 0);
        lv_obj_set_style_text_font(name, &icb_ui_28, 0);
        lv_obj_set_size(name,216,36);lv_label_set_long_mode(name,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(name,LV_TEXT_ALIGN_CENTER,0);
        lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, -34);
        lv_obj_t *im = brewer_picture(b, brewer, 176);
        if (im) lv_obj_align(im, LV_ALIGN_CENTER, 0, -40);
        const brewer_visual_t *v = brewer_visual(brewer);
        if (v) {
            lv_obj_t *sub = lv_label_create(b);
            lv_obj_set_style_text_font(sub, &icb_small_20, 0);
            lv_obj_set_style_text_color(sub, lv_color_hex(C_MUTED), 0);
            lv_label_set_text(sub, v->subtitle);
            lv_obj_set_size(sub,216,26);lv_label_set_long_mode(sub,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(sub,LV_TEXT_ALIGN_CENTER,0);
            lv_obj_align(sub, LV_ALIGN_BOTTOM_MID, 0, -5);
        }
        lv_obj_add_event_cb(b, brewer_clicked, LV_EVENT_CLICKED, (void *)brewer);
    }
    show(rail_empty, shown == 0);
    lv_screen_load(brewers);
}

static void owned_toggled(lv_event_t *e)
{
    brewer_set_owned(lv_event_get_user_data(e), lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

// Settings > My brewers: one card per brewer that has recipes; tap to show or hide it.
static void open_mine(lv_event_t *e)
{
    (void)e;
    lv_obj_clean(mine_grid);
    for (int i = 0; i < recipes_count(); ++i) {
        const char *brewer = nth_brewer(i);
        if (brewer == NULL) continue;
        lv_obj_t *b = button(mine_grid, brewer, 176, 150, &icb_small_20);
        brand_card(b);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CHECKABLE);
        lv_obj_set_style_opa(b, LV_OPA_40, 0); // hidden: dimmed
        lv_obj_set_style_opa(b, LV_OPA_COVER, LV_STATE_CHECKED);
        lv_obj_set_style_border_color(b, lv_color_hex(C_ACCENT), LV_STATE_CHECKED);
        lv_obj_set_style_border_width(b, 3, LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(b, lv_color_hex(C_SURFACE), LV_STATE_CHECKED); // theme turned it cream under white text
        if (brewer_owned(brewer)) lv_obj_add_state(b, LV_STATE_CHECKED);
        lv_obj_align(lv_obj_get_child(b, 0), LV_ALIGN_BOTTOM_MID, 0, -2);
        lv_obj_t *im = brewer_picture(b, brewer, 100);
        if (im) lv_obj_align(im, LV_ALIGN_TOP_MID, 0, -4);
        lv_obj_add_event_cb(b, owned_toggled, LV_EVENT_VALUE_CHANGED, (void *)brewer);
    }
    lv_screen_load(mine);
}

void brew_ui_build_settings(lv_obj_t *settings)
{
    lv_obj_t *recent=button(settings,"Recent brews",196,54,&icb_small_20);
    brand_outline(recent);lv_obj_align(recent,LV_ALIGN_TOP_RIGHT,-20,30);
    lv_obj_add_event_cb(recent,open_history,LV_EVENT_CLICKED,NULL);
    mine = new_screen();
    lv_obj_t *back = button(mine, "Back", 150, 64, NULL);
    brand_outline(back);
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 16, 16);
    lv_obj_add_event_cb(back, go_to, LV_EVENT_CLICKED, settings);
    lv_label_set_text(label(mine, &icb_title_36, LV_ALIGN_TOP_MID, 0, 34), "My brewers");
    lv_obj_t *hint = label(mine, &icb_small_20, LV_ALIGN_TOP_MID, 0, 84);
    lv_obj_set_style_text_color(hint, lv_color_hex(C_MUTED), 0);
    lv_label_set_text(hint, "Tap the brewers you own. Only these appear in Guided brew.");
    mine_grid = lv_obj_create(mine);
    lv_obj_remove_style_all(mine_grid);
    lv_obj_set_size(mine_grid, 760, 350);
    lv_obj_align(mine_grid, LV_ALIGN_TOP_MID, 0, 120);
    lv_obj_set_flex_flow(mine_grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_gap(mine_grid, 12, 0);
    lv_obj_set_style_pad_top(mine_grid, 6, 0);
    lv_obj_set_scroll_dir(mine_grid, LV_DIR_VER);

    lv_obj_t *open = button(settings, "My brewers", 360, 64, NULL);
    brand_outline(open);
    lv_obj_align(open, LV_ALIGN_TOP_MID, 190, 330); // 2 x 2 with Display, Connections, Diagnostics
    lv_obj_add_event_cb(open, open_mine, LV_EVENT_CLICKED, NULL);
}

void brew_ui_build(lv_obj_t *home_screen)
{
    home = home_screen;
    build_records_ui();
    brew = heap_caps_calloc(1, sizeof(*brew), MALLOC_CAP_SPIRAM);
    assert(brew);

    recipes = new_screen();
    summary = new_screen();
    ready = new_screen();
    brewers = new_screen();
    lv_obj_t *back = button(brewers, "Back", 150, 64, NULL);
    brand_outline(back);
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 16, 16);
    lv_obj_t *head = label(brewers, &icb_title_36, LV_ALIGN_TOP_MID, 0, 34);
    lv_label_set_text(head, "Choose a brewer");
    lv_obj_add_event_cb(lv_obj_get_child(brewers, 0), go_to, LV_EVENT_CLICKED, home);
    rail = lv_obj_create(brewers);
    lv_obj_remove_style_all(rail);
    lv_obj_set_size(rail, 760, 320);
    lv_obj_align(rail, LV_ALIGN_TOP_MID, 0, 104);
    lv_obj_set_flex_flow(rail, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(rail, 14, 0);
    lv_obj_set_scroll_dir(rail, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(rail, LV_SCROLL_SNAP_CENTER);
    lv_obj_t *hint = label(brewers, &icb_small_20, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_label_set_text(hint, "Swipe to explore - tap to select");
    rail_empty = label(brewers, &icb_ui_28, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_text_color(rail_empty, lv_color_hex(C_MUTED), 0);
    lv_label_set_text(rail_empty, "No brewers to show.\nChoose yours in Settings > My brewers.");
    lv_obj_set_style_text_align(rail_empty, LV_TEXT_ALIGN_CENTER, 0);

    screen=new_screen();
    recipe_caption=fixed_text(screen,20,34,350,32,&icb_small_20,"");
    stage_count=fixed_text(screen,430,34,350,32,&icb_small_20,"");
    progress=lv_bar_create(screen);lv_obj_set_pos(progress,0,474);lv_obj_set_size(progress,800,6);lv_obj_set_style_radius(progress,0,LV_PART_MAIN);lv_obj_set_style_radius(progress,0,LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(progress,lv_color_hex(C_HAIRLINE),LV_PART_MAIN);
    lv_obj_set_style_bg_color(progress,lv_color_hex(C_ACCENT),LV_PART_INDICATOR);
    title=fixed_text(screen,24,92,752,48,&icb_title_36,"");
    instr=fixed_text(screen,24,144,752,56,&icb_small_20,"");
    metric_caption=fixed_text(screen,24,212,368,27,&icb_small_20,"Water");
    fixed_text(screen,408,212,368,27,&icb_small_20,"Total brew time");
    weight=fixed_text(screen,24,242,368,64,&icb_ui_48,"");
    timer=fixed_text(screen,408,242,368,64,&icb_ui_48,"");
    flow=fixed_text(screen,24,310,752,36,&icb_ui_28,"");
    guide=fixed_text(screen,24,350,752,27,&icb_small_20,"");
    lv_obj_set_style_text_color(guide,lv_color_hex(C_ACCENT),0);
    next=fixed_text(screen,210,391,370,74,&icb_small_20,"");
    cancel=fixed_button(screen,20,400,180,64,"Hold to cancel",NULL,NULL,true);
    lv_obj_add_event_cb(cancel,cancel_held,LV_EVENT_LONG_PRESSED,NULL);
    primary=fixed_button(screen,590,400,190,64,"Done",primary_clicked,NULL,false);
    primary_label=lv_obj_get_child(primary,0);
    lv_obj_t *start=button(home,"Start a brew",356,64,&icb_ui_28);
    lv_obj_set_pos(start,24,230);
    lv_obj_add_event_cb(start,open_brewers,LV_EVENT_CLICKED,NULL);
    lv_timer_create(update,50,NULL);
}
