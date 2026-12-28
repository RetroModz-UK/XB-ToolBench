/***************************************************************************
 *   XB-ToolBench: the hidden 256KB slot (Bank1).                          *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 ***************************************************************************/
#include "HiddenSlot.h"
#include "FlashMenuActions.h"
#include "MenuInits.h"
#include "boot.h"
#include "lpcmod_v1.h"
#include "string.h"

TEXTMENUITEM *HiddenSlotToggle(TEXTMENU *menu) {
    static TEXTMENUITEM *item = NULL;
    TEXTMENUITEM        *first = menu->firstMenuItem;

    if (item != NULL) { // it is always second
        first->nextMenuItem = item->nextMenuItem;
        if (item->nextMenuItem != NULL) {
            item->nextMenuItem->previousMenuItem = first;
        }
        free(item->functionDataPtr);
        free(item);
        item = NULL;
        return first;
    }
    item = calloc(1, sizeof(TEXTMENUITEM));
    strcpy(item->szCaption, "Hidden slot (256KB)");
    item->functionPtr                   = BankSelectDynamic;
    item->functionDataPtr               = malloc(sizeof(FlashBank));
    *(FlashBank *)item->functionDataPtr = FlashBank_256Bank;
    item->dataPtrAlloc                  = true;
    item->previousMenuItem              = first;
    item->nextMenuItem                  = first->nextMenuItem;
    if (first->nextMenuItem != NULL) {
        first->nextMenuItem->previousMenuItem = item;
    }
    first->nextMenuItem = item;
    return item;
}
