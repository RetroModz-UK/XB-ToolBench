////////////////////// compile-time options ////////////////////////////////

// Hidden ID. XBlast's own updater checks it, so it must stay as it is.
#define PROG_NAME "XBlast OS"

// XB-ToolBench BIOS: the name and version shown on screen
// The hardware tests, opened from the Boot tab
#define DIAG_NAME "XB-Diag"
#define DISPLAY_NAME "XB-ToolBench"
#define DISPLAY_VERSION "0.8.2 BETA"
// The orange BETA badge beside the logo. Delete this line when it is no longer a beta.
#define SHOW_BETA_BADGE

//XBlast OS version number
#define VERSION "0.65"

// selects between the supported video modes, see boot.h for enum listing those available
//#define VIDEO_PREFERRED_MODE VIDEO_MODE_800x600
#define VIDEO_PREFERRED_MODE VIDEO_MODE_640x480

//Uncomment to include BIOS flashing support from CD
#define FLASH

//Uncomment to enable the 'advanced menu'
#define ADVANCED_MENU

//Time to wait in seconds before auto-selecting default boot item
#define BOOT_TIMEWAIT 0

//Time to wait in seconds before auto-selecting default menu item
#define MENU_TIMEWAIT 5

//Uncomment to make connected Xpads rumble briefly at init.
//#define XPAD_VIBRA_STARTUP

//Uncomment for ultra-quiet mode. Menu is still present, but not
//shown unless you move the xpad. Just backdrop->boot, otherwise
#define SILENT_MODE

// display a line like Composite 480 detected if uncommented
#undef REPORT_VIDEO_MODE

#undef DEBUG_MODE
// enable/ disable Etherboot
#undef ETHERBOOT
// enable/ disable LWIP
#define LWIP

