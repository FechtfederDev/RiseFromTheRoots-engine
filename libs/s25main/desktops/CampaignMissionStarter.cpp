// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CampaignMissionStarter.h"
#include "WindowManager.h"
#include "ingameWindows/iwConnecting.h"
#include "ingameWindows/iwMsgbox.h"
#include "network/GameClient.h"
#include "gameData/CampaignDescription.h"
#include <mygettext/mygettext.h>

namespace {
constexpr unsigned ID_msgBoxError = 0;
}

void CampaignMissionStarter::start(Window& desktop, const CampaignDescription& campaign, const unsigned missionIdx)
{
    MapDescription map{campaign.getMapFilePath(missionIdx), MapType::OldMap, campaign.getLuaFilePath(missionIdx)};
    if(!GAMECLIENT.hostGame(csi_, map))
    {
        WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Error"), _("Hosting of game not possible"), &desktop,
                                                      MsgboxButton::Ok, MsgboxIcon::ExclamationRed, ID_msgBoxError));
    } else
    {
        iwConnecting& wnd = WINDOWMANAGER.show(std::make_unique<iwConnecting>(csi_.type, nullptr));
        onErrorConnection_ = wnd.onError.connect([&desktop](ClientError error) {
            WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_("Error"), clientErrorToStr(error), &desktop,
                                                          MsgboxButton::Ok, MsgboxIcon::ExclamationRed,
                                                          ID_msgBoxError));
        });
    }
}
