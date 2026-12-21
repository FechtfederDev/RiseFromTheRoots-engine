// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "network/CreateServerInfo.h"
#include <boost/signals2/connection.hpp>

class Window;
struct CampaignDescription;

/// Hosts a mission of a campaign: the game of the host is created and the window "Connecting" is shown, an error is
/// shown in a message box above the given desktop. Shared by the desktops that start missions.
class CampaignMissionStarter
{
public:
    explicit CampaignMissionStarter(CreateServerInfo csi) : csi_(std::move(csi)) {}

    const CreateServerInfo& getServerInfo() const { return csi_; }
    void start(Window& desktop, const CampaignDescription& campaign, unsigned missionIdx);

private:
    CreateServerInfo csi_;
    boost::signals2::scoped_connection onErrorConnection_;
};
