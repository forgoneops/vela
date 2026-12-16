#include "pointer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct zwlr_virtual_pointer_manager_v1 *mgr;
static void bind_manager(void *data, struct wl_registry *reg, uint32_t id, const char *name, uint32_t version){
 if (!strcmp(name,zwlr_virtual_pointer_manager_v1_interface.name)) mgr=wl_registry_bind(reg,id,&zwlr_virtual_pointer_manager_v1_interface,1);
}
static void gone(void *data, struct wl_registry *reg, uint32_t id){}
int main(int argc, char **argv){
 const char *root=getenv("VELA_ISOLATED_DISPLAY");
 if(!root || !getenv("XDG_RUNTIME_DIR") || strcmp(root,getenv("XDG_RUNTIME_DIR")) || !strstr(root,"/vela-display-") || !getenv("WAYLAND_DISPLAY") || strchr(getenv("WAYLAND_DISPLAY"),'/'))return 2;
 struct wl_display *d=wl_display_connect(NULL); if(!d)return 3;
 struct wl_registry *r=wl_display_get_registry(d);
 const struct wl_registry_listener l={bind_manager,gone};wl_registry_add_listener(r,&l,NULL);wl_display_roundtrip(d); if(!mgr)return 4;
 struct zwlr_virtual_pointer_v1 *p=zwlr_virtual_pointer_manager_v1_create_virtual_pointer(mgr,NULL);
 unsigned x,t=0;
 if(argc==2 && !strcmp(argv[1],"--click")) {
   // Publish the seat capability before Qt binds its input devices.
   if(wl_display_roundtrip(d)<0)return 5;
   puts("ready");fflush(stdout);
   unsigned y;
   char line[80];
   while(fgets(line, sizeof line, stdin)) {
     int steps = 0;
     unsigned end_x, end_y;
     int drag = sscanf(line, "drag %u%u%u%u", &x, &y, &end_x, &end_y) == 4;
     if(!drag && (sscanf(line, "%u%u%d", &x, &y, &steps)<2 || steps < -32 || steps > 32))return 6;
     zwlr_virtual_pointer_v1_motion_absolute(p,++t,x,y,1280,800);
     zwlr_virtual_pointer_v1_frame(p);
     if(wl_display_roundtrip(d)<0)return 5;
     if(steps) {
       zwlr_virtual_pointer_v1_axis_source(p, WL_POINTER_AXIS_SOURCE_WHEEL);
       zwlr_virtual_pointer_v1_axis_discrete(p,++t,WL_POINTER_AXIS_VERTICAL_SCROLL,
                                            wl_fixed_from_int(10*steps),steps);
       zwlr_virtual_pointer_v1_frame(p);
       if(wl_display_roundtrip(d)<0)return 5;
       puts("scrolled");fflush(stdout);continue;
     }
     for(int down=1;down>=0;--down) {
       zwlr_virtual_pointer_v1_button(p,++t,0x110,down);
       zwlr_virtual_pointer_v1_frame(p);
       if(wl_display_roundtrip(d)<0)return 5;
       if(down && drag) {
         zwlr_virtual_pointer_v1_motion_absolute(p,++t,end_x,end_y,1280,800);
         zwlr_virtual_pointer_v1_frame(p);
         if(wl_display_roundtrip(d)<0)return 5;
       }
     }
     puts(drag ? "dragged" : "clicked");fflush(stdout);
   }
   wl_display_disconnect(d);return 0;
 }
 while(scanf("%u",&x)==1){zwlr_virtual_pointer_v1_motion_absolute(p,++t,x,63,1280,800);zwlr_virtual_pointer_v1_frame(p);wl_display_roundtrip(d);puts("moved");fflush(stdout);}
 wl_display_disconnect(d);return 0;
}
