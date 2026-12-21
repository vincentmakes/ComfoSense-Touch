#ifndef GUI_NETWORK_VIEW_H
#define GUI_NETWORK_VIEW_H

// ============================================================================
// What the NETWORK screen (screen_network.c) shows and what it asks for.
// Plain C, no LVGL: the firmware fills a GUI_NetworkView_t and hands it over;
// the screen never acts by itself, it leaves a request that loop() takes.
// ============================================================================

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    GUI_NET_WIFI_OFF,
    GUI_NET_WIFI_NOT_SET,          // on, no network stored
    GUI_NET_WIFI_NOT_CONNECTED,
    GUI_NET_WIFI_CONNECTED
} GUI_NetWifiState_t;

typedef enum {
    GUI_NET_TIME_NONE,
    GUI_NET_TIME_INTERNET,
    GUI_NET_TIME_UNIT
} GUI_NetTime_t;

typedef struct {
    bool wifi_on;                  // position of the switch
    bool wifi_locked;              // remote client: Wi-Fi stays on, the switch is dimmed
    uint8_t wifi_state;            // GUI_NetWifiState_t
    char ssid[33];                 // "" = not set
    bool portal_open;
    bool portal_can_stop;          // false at the first start: no STOP, no time limit
    uint16_t portal_minutes_left;  // 0 = no "Closes in" line
    char ap_name[20];              // "ComfoSense-A1B2"
    char ap_pass[16];              // "7KQ4-MXWP"
    char portal_addr[16];          // "192.168.4.1"
    bool client_mode;
    uint8_t time_source;           // GUI_NetTime_t
} GUI_NetworkView_t;

// Changes widgets only where a value changed (the switch always follows
// wifi_on: it is the truth after a request); asks for a redraw only while the
// network screen is shown. Returns while the screen is NULL (headless).
void GUI_update_network_view(const GUI_NetworkView_t* v);

typedef enum {
    GUI_NET_REQ_NONE,
    GUI_NET_REQ_WIFI_ON,
    GUI_NET_REQ_WIFI_OFF,
    GUI_NET_REQ_PORTAL_START,
    GUI_NET_REQ_PORTAL_STOP
} GUI_NetRequest_t;

// The last request of the screen, cleared by the call (read by loop())
GUI_NetRequest_t GUI_take_network_request(void);

// True while the setup portal of the first start is open (portal_open and
// not portal_can_stop): GUI_process_navigation() then keeps the NETWORK page
// shown (no return to the main page after 60 s idle; the screen-off return
// stays)
bool GUI_network_holds_page(void);

#ifdef __cplusplus
}
#endif

#endif
