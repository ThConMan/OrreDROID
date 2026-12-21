#!/bin/bash
# Runs tools/touch_pc.sh's build in a folder of its own (its saves and settings too), silent, without controllers:
#   tools/touch_pc_run.sh SECONDS "touches (COLO_TOUCH_TEST)" "frames to photograph"      DISC=path to the game's .iso
cd "$(dirname "$0")/../build/pc-touch" || exit 1
mkdir -p run/shots run/appdata
P=$(pwd -W)
D=${DATA:-$P/run/appdata}   # its saves and settings
cd run || exit 1
rm -f shots/*
APPDATA="$D" LOCALAPPDATA="$D" COLO_DISC=$DISC COLO_AUDIO=${AUDIO:-0} COLO_TOUCH=1 COLO_TOUCH_TEST=$2 \
SMS_GX_BACKEND=${BACKEND:-vulkan} SMS_GX_SCALE=${SCALE:-2} COLO_FPS=${FPS:-30} COLO_WIDESCREEN=auto SMS_TEXTURE_PACKS=0 SMS_WINDOW_SIZE=${SIZE:-1278x590} \
SDL_WINDOW_NO_ACTIVATION_WHEN_SHOWN=1 SDL_XINPUT_ENABLED=0 SDL_JOYSTICK_HIDAPI=0 SDL_JOYSTICK_RAWINPUT=0 SDL_DIRECTINPUT_ENABLED=0 SDL_JOYSTICK_WGI=0 SMS_WINDOW_SHOTS=$3 SMS_SHOT_DIR=shots timeout "$1" ../colosseum-touch.exe > log.txt 2>&1
echo "exit $?"
