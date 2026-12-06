// SPDX-License-Identifier: Apache-2.0
// Test-only compositor: no desktop seat or real input injection.
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-server.h>
#include "gxde-ai-input-server.h"
static const char *mode;
static void destroy(struct wl_client *c, struct wl_resource *r) {(void)c; wl_resource_destroy(r);}
static void move(struct wl_client *c, struct wl_resource *r, wl_fixed_t x, wl_fixed_t y) {
    (void)c; puts("move");
    if (!strcmp(mode,"revoke")) gxde_ai_input_use_session_v1_send_closed(r,5);
    else gxde_ai_input_use_session_v1_send_position(r,x,y);
}
static void button(struct wl_client *c, struct wl_resource *r, uint32_t key, uint32_t state) {
    (void)c;(void)r;printf("button %u %u\n",key,state);
}
static void scroll_input(struct wl_client *c, struct wl_resource *r, uint32_t axis, wl_fixed_t d) {
    (void)c;(void)r;printf("scroll %u %.2f\n",axis,wl_fixed_to_double(d));
}
static void key_input(struct wl_client *c, struct wl_resource *r, uint32_t key, uint32_t state) {
    (void)c;(void)r;printf("key %u %u\n",key,state);
}
static const struct gxde_ai_input_use_session_v1_interface session_impl = {destroy,move,button,scroll_input,key_input};
static void create(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    (void)r;puts("create_session");
    struct wl_resource *s=wl_resource_create(c,&gxde_ai_input_use_session_v1_interface,1,id);
    wl_resource_set_implementation(s,&session_impl,NULL,NULL);
    if (!strcmp(mode,"deny")) gxde_ai_input_use_session_v1_send_closed(s,3);
    else if (strcmp(mode,"pending")) {
        gxde_ai_input_use_session_v1_send_ready(s,2);
        gxde_ai_input_use_session_v1_send_position(s,wl_fixed_from_int(-50),wl_fixed_from_int(20));
    }
}
static const struct gxde_ai_input_use_manager_v1_interface manager_impl={destroy,create};
static void bind_manager(struct wl_client *c, void *data, uint32_t v, uint32_t id) {
    (void)data;(void)v;
    struct wl_resource *r=wl_resource_create(c,&gxde_ai_input_use_manager_v1_interface,1,id);
    wl_resource_set_implementation(r,&manager_impl,NULL,NULL);
}
int main(int argc,char **argv) {
    mode=argc>1?argv[1]:"normal";
    setvbuf(stdout,NULL,_IOLBF,0);
    struct wl_display *d=wl_display_create();
    if (strcmp(mode,"absent")) wl_global_create(d,&gxde_ai_input_use_manager_v1_interface,1,NULL,bind_manager);
    const char *name=wl_display_add_socket_auto(d);
    if (!name) return 1;
    puts(name);wl_display_run(d);wl_display_destroy(d);return 0;
}
