#!/bin/bash

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR=/$directory/ports/opensk
BINARY=osk.${DEVICE_ARCH}

cd "$GAMEDIR"

> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

mkdir -p "$GAMEDIR/conf/saves" "$GAMEDIR/gamedata"

if [ ! -f "$GAMEDIR/gamedata/opensk_manifest.txt" ]; then
  pm_show_error "No converted Skyrim data found. Convert your own copy of Skyrim (2011) on a PC with the OpenSK converters and copy the converted files, including opensk_manifest.txt, into ports/opensk/gamedata/, then launch again. Skyrim Special Edition data does not work." --title "Game files missing" --type warning
  exit 1
fi

chmod +x "$GAMEDIR/$BINARY"

$GPTOKEYB2 "$BINARY" > /dev/null 2>&1 &

pm_platform_helper "$GAMEDIR/$BINARY"

./$BINARY

pm_finish
