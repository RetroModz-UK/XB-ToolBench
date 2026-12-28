/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "BootIde.h"
#include "InfoMenuActions.h"
#include "MenuInits.h"
#include "include/boot.h"
#include "string.h"

TEXTMENU *InfoMenuInit(void) {
    TEXTMENUITEM *itemPtr;
    TEXTMENU     *menuPtr;

    menuPtr = calloc(1, sizeof(TEXTMENU));
    strcpy(menuPtr->szCaption, "Console info");

    itemPtr = calloc(1, sizeof(TEXTMENUITEM));
    sprintf(itemPtr->szCaption, "Temperature");
    itemPtr->functionPtr = ShowTemperature;
    TextMenuAddItem(menuPtr, itemPtr);

    itemPtr = calloc(1, sizeof(TEXTMENUITEM));
    sprintf(itemPtr->szCaption, "Video");
    itemPtr->functionPtr = ShowVideo;
    TextMenuAddItem(menuPtr, itemPtr);

    itemPtr = calloc(1, sizeof(TEXTMENUITEM));
    sprintf(itemPtr->szCaption, "EEPROM");
    itemPtr->functionPtr = ShowEeprom;
    TextMenuAddItem(menuPtr, itemPtr);

    itemPtr = calloc(1, sizeof(TEXTMENUITEM));
    sprintf(itemPtr->szCaption, "Flash Device");
    itemPtr->functionPtr = ShowFlashChip;
    TextMenuAddItem(menuPtr, itemPtr);

    itemPtr = calloc(1, sizeof(TEXTMENUITEM));
    sprintf(itemPtr->szCaption, "SMC");
    itemPtr->functionPtr = ShowSMC;
    TextMenuAddItem(menuPtr, itemPtr);

    itemPtr = calloc(1, sizeof(TEXTMENUITEM));
    sprintf(itemPtr->szCaption, "Unsaved changes");
    itemPtr->functionPtr = UncommittedChangesMenuDynamic;
    TextMenuAddItem(menuPtr, itemPtr);

    itemPtr = calloc(1, sizeof(TEXTMENUITEM));
    strcpy(itemPtr->szCaption, "About");
    itemPtr->functionPtr = ShowAbout;
    TextMenuAddItem(menuPtr, itemPtr);

    return menuPtr;
}
