# SkyWatch 0.4: Remote ID drone detection

Passive receiver for Open Drone ID (ASTM F3411) over Bluetooth LE and Wi-Fi beacons.

## Build and run (Linux Mint)
    sudo apt install build-essential cmake qt6-base-dev network-manager bluez iw
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j"$(nproc)"
    ./build/SkyWatch

Enter the laptop latitude and longitude (decimal degrees, e.g. from a phone GPS),
then press Start detection. "Run simulation" shows the radar without a drone.
Press F10 to toggle full screen (Esc leaves it). Do not run as root.

## How distance works
Ground distance between the position the drone broadcasts and the position you enter.
It is not estimated from signal strength. It is only as accurate as both positions.

## Limits
- Drones without Remote ID, or with it switched off, are not detected.
- Broadcasts are unauthenticated and can be spoofed. Confirm visually.
- Wi-Fi is sampled from scan results about every 8 s, so beacons can be missed. Wi-Fi NaN is not supported.
- Bluetooth uses adapter hci0. Long Range (BT5) reception depends on your hardware.
- No OcuSync decoding, jamming or aircraft control.

Real detections are logged to ~/.local/share/SkyWatch/SkyWatch/detections.csv
