# Chronicles of settlements

Each `*.chronicle` file is the course of one game as plain text, drawn on the title page of the main menu: buildings,
flags and roads of one player with the game frame they appeared or vanished, the border and the carriers sampled at
intervals. The files are written from a replay by the capture mode (`--control`, command `chronicle`). They hold no
graphics.

- `romans.chronicle`: Romans on the map Hochebene (`MAPS/NEW/Hochebene.swd`, GPL-3.0-or-later), 20 minutes.
- `vikings.chronicle`: Vikings on the map Starmie (`MAPS/NEW/sfstar.swd`, same licence), 13 minutes.
- `africans.chronicle`: Africans on the map Brandfleck (`MAPS/NEW/brandfleco.swd`, same licence), 11 minutes.
- `japanese.chronicle`: Japanese on the map Wagenrad (`MAPS/NEW/WAGE_0_3.SWD`, same licence), 11 minutes.
- `babylonians.chronicle`: Babylonians on the map Der grosse See (`MAPS/NEW/DerGrosseSee.swd`, same licence), 11 minutes.

Format, one record per line, coordinates are map nodes, times are game frames:

    rttr-chronicle 1
    map WIDTH HEIGHT
    player INDEX NATION RRGGBB HQ_X HQ_Y
    end GF
    b GF X Y TYPE s|d|g                building site placed, building done, building gone (TYPE = BuildingType)
    f GF X Y +|-                       flag placed, removed
    r GF + ID X Y X Y ...              road built with its points from flag to flag or door
    r GF - ID                          road removed
    border GF X Y X Y ...              nodes of the territory next to the outside
    carriers GF X Y X Y ...            carriers and donkeys of the roads

The records are sorted by game frame. Readers skip records of other kinds.
