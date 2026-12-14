# pi-embedded-lab

Hands-on notes and code from building small Linux images for a Raspberry Pi 3 Model B, once with Yocto and once with Buildroot, and checking the hardware interfaces from userspace. Second board (December 2026): a **Raspberry Pi Zero W**, reached only over Bluetooth, with no cable network at all (see [Pi Zero W](#pi-zero-w-bluetooth-only-access)). Host: Ubuntu 24.04 for the image builds, upgraded to 26.04 later (the camera work was done on 26.04). The numbers below were measured on this setup; where something was not measured, it says so.

## What is here

| Path | Contents |
|---|---|
| `yocto-lab/meta-lab/` | A small Yocto layer (scarthgap): `hello`, `gpioinfo-mini`, `undervolt-watch` (systemd service that logs the Pi under-voltage flag) and a class that installs an SSH public key |
| `yocto-lab/local.conf.sample` | The `local.conf` lines this lab adds for the Pi 3 (systemd, I2C/SPI, hwmon, USB camera) |
| `yocto-lab/local.conf.zerow.sample` | The same for the Pi Zero W (`raspberrypi0-wifi`): Bluetooth PAN, key-only SSH |
| `yocto-lab/meta-lab/recipes-lab/bt-pan/` | Bluetooth network access point for the Zero W: bridge `pan0` with DHCP, NAP, pairing agent, time-limited pairing window |
| `yocto-lab/meta-lab/recipes-lab/wifi-ap/`, `classes/wifiap.bbclass` | WiFi access point on the Zero W (hostapd, WPA2, DHCP); the passphrase comes from your own `local.conf` |
| `yocto-lab/meta-lab/wic/zerow-ro-3part.wks`, `recipes-lab/ro-state/` | Read-only root with a writable `/data` partition; journal in RAM; SSH host key and Bluetooth state kept on `/data` |
| `yocto-lab/meta-lab/recipes-lab/oled-status/` | Status display on an SH1106 128x64 I2C OLED, plain C |
| `yocto-lab/meta-lab/recipes-lab/usb-gadget-net/` | USB gadget Ethernet on the Zero W's OTG port (written, not used in the first image) |
| `buildroot-lab/` | Buildroot config fragment, firmware `config.txt`, rootfs overlay |
| `piproj/` | CMake aarch64 cross-compile project: `hello`, `gpioinfo_mini`, `spi_loopback`, `belt_counter` (see the demo below) |
| `piproj/tools/` | PC-side helpers: `belt_ui.py` (browser control page for `belt_counter`), `pi_cam_relay.py` (live MJPG from the Pi camera to a browser), `pi_monitor.sh` (temperature / under-voltage / load log) |
| `docs/` | [Buildroot vs Yocto](docs/buildroot-vs-yocto.md), [verified results](docs/results.md), [workspace layout](docs/workspace-layout.md) |

Not included: poky, meta-openembedded, meta-raspberrypi (clone them, see below), build output, downloads and images.

## Demo: object counting on the Pi with a USB camera, live view in the browser over SSH

![Belt counter demo: three objects cross the green line and the counter goes from 0 to 3](docs/belt-counter-demo.gif)

*7-second screen recording of the control page (looping GIF; the full-quality [MP4](docs/belt-counter-demo.mp4) can be downloaded).* A sheet of paper with three small objects is the "belt". The camera is moved to the right over the fixed sheet, so the objects travel to the left across the green line, and the counter goes from 0 to 3.

How the PC, the Pi and the camera are connected: see the [hardware setup diagram](#hardware-setup) further down.

How it works: `belt_counter` runs on the Pi (C, V4L2, YUYV 320x240 at 30 fps). Each frame it estimates the brightness and colour of the sheet, finds objects that differ from it, tracks them and counts how many cross the line. The PC runs `belt_ui.py`, a small Python server that starts the program over SSH and shows the live image, the boxes and the counter in a browser, with Start, Stop and Reset buttons and sliders for the line position and the sensitivity.

On the Pi 3 it takes about 6 ms per frame (about 20 % of one core, about 10 % of the whole CPU including SSH, measured while 15 images per second were sent to the PC; the clip above was recorded with 30). The detection is plain C without any vision library.

```bash
cmake -S piproj -B piproj/build -DCMAKE_TOOLCHAIN_FILE=piproj/cmake/aarch64-linux-gnu.cmake
cmake --build piproj/build --target belt_counter
ssh root@<pi> 'cat > /home/root/belt_counter && chmod +x /home/root/belt_counter' < piproj/build/belt_counter
PI_HOST=<pi address> PI_KEY=<private key> python3 piproj/tools/belt_ui.py   # then open http://localhost:8080/
```

What the clip shows, and what it does not:
- One run, three of three objects counted, nothing counted that should not have been. The program has a built-in self-test with synthetic frames (`belt_counter --selftest`) that passes on the PC and on the Pi; the real-object result is a single run, not a statistic.
- The large yellow box at the right edge in the first seconds is the shadowed part of the sheet. It was tracked as an "object" but never crossed the line, so it was not counted. It is a false detection that is visible in the clip.
- It assumes even, shadow-free lighting, as on a belt station with controlled light. Shadows and glare can create false boxes or hide objects. A white object on white paper is invisible.
- Not tested yet: repeatability over many runs, speed limits, the opposite direction with real objects, and several objects very close together.

## Pi Zero W: Bluetooth-only access

The same Yocto layer, built for a Pi Zero W, with Bluetooth as the only way in: the PC pairs with the Pi, NetworkManager opens a Bluetooth PAN link, the Pi hands out an address by DHCP and SSH runs over that link. A USB-serial adapter on the GPIO header was used to see the boot and to debug.

| | Raspberry Pi 3 Model B | Raspberry Pi Zero W |
|---|---|---|
| CPU | 4 x Cortex-A53, 64-bit (aarch64) | 1 x ARM1176, ARMv6, 32-bit |
| RAM | 1 GB | 512 MB |
| Network | Ethernet + WiFi + Bluetooth | WiFi + Bluetooth only |
| Yocto `MACHINE` | `raspberrypi3-64` | `raspberrypi0-wifi` |
| How we reach it | SSH over wired Ethernet | SSH over Bluetooth PAN (10.44.0.1) |
| Cross-compiling | Ubuntu's `aarch64-linux-gnu` gcc (CMake toolchain in `piproj/`) | Yocto SDK or a recipe; Ubuntu's armhf gcc builds ARMv7 code that can fail on ARMv6 |
| First Yocto build | a few hours | 2 h 12 min, about 3300 of 5374 tasks (the rest reused from the Pi 3 cache), about 12 GB of disk |

Later the same day the Zero W also got its own **WiFi access point** (ping about 8 ms, against 20-40 ms over Bluetooth), a **read-only root filesystem** (idle writes to the SD card went from about 276 KB per hour to zero after the first minutes) and an **SH1106 OLED** status display. Numbers: [verified results](docs/results.md).

Measured on the Zero W: pairing, PAN link with a DHCP address on the PC, ping about 20-30 ms, SSH login with the key. Without the key, an empty password is refused (`Permission denied (publickey,password)`).

Problems found on the way:
- `core-image-minimal` did not contain the Bluetooth firmware: the machine's recommended firmware packages only come with `packagegroup-base`. The image now installs `bluez-firmware-rpidistro-bcm43430a1-hcd` explicitly.
- The SSH key class wrote the key to `/home/root/.ssh`, but root's home in `/etc/passwd` is `/root`. **On the Pi 3 the key was therefore never used:** logins worked only because the development setting `debug-tweaks` allows an empty root password. The class now reads the home directory from the image; the Zero W image has no `debug-tweaks`, so SSH there is really key-only. The Pi 3 image has not been rebuilt with the fix yet.
- The PC sometimes missed the pairing window after boot; opening it on the serial console worked. A longer window is planned.

Just Works pairing (no PIN) during the window means anyone nearby could pair in that time; this is acceptable for a lab, not for a product.

## Build the Yocto image

```bash
mkdir yocto-lab && cd yocto-lab
git clone -b scarthgap https://git.yoctoproject.org/poky
git clone -b scarthgap https://git.openembedded.org/meta-openembedded
git clone -b scarthgap https://git.yoctoproject.org/meta-raspberrypi
# put this repo's yocto-lab/meta-lab next to them
# last tested commits: poky 6b7c106, meta-openembedded 2db6aec, meta-raspberrypi 018d444
source poky/oe-init-build-env build
# add the layers to conf/bblayers.conf (meta-oe, meta-python, meta-networking, meta-raspberrypi, meta-lab)
# append the lines from local.conf.sample to conf/local.conf and set LAB_SSH_PUBKEY
bitbake core-image-minimal
```

`LAB_SSH_PUBKEY` must be set in your own `local.conf`; the class refuses to build without it, and no key is stored in this repo.

## Build the Buildroot image

```bash
# Buildroot 2026.02.3 unpacked next to this repo's buildroot-lab/ folder
LAB=$PWD/buildroot-lab; OUT=$LAB/out; BR=<path to buildroot-2026.02.3>
make -C $BR O=$OUT raspberrypi3_64_defconfig
sed "s|@LAB@|$LAB|g" $LAB/lab.fragment.in >> $OUT/.config
# put your public key in $LAB/overlay/root/.ssh/authorized_keys (mode 600), see authorized_keys.example
make -C $BR O=$OUT olddefconfig && make -C $BR O=$OUT -j$(nproc)
# result: $OUT/images/sdcard.img
```

## Cross-compile the test programs

```bash
cmake -S piproj -B piproj/build -DCMAKE_TOOLCHAIN_FILE=piproj/cmake/aarch64-linux-gnu.cmake
cmake --build piproj/build
```

The `deploy` target uses `scp`. The Yocto and Buildroot images here use Dropbear, which has no `scp`; copy with `ssh root@<ip> 'cat > /tmp/prog' < prog` instead.

## Hardware setup

![Lab setup: the PC and the Raspberry Pi 3 are on the same wired network through a router; a USB webcam and a 5 V power supply are plugged into the Pi; an optional USB-serial adapter goes to the Pi's GPIO header](docs/setup-diagram.svg)

The PC and the Pi are on the same wired network; the Pi gets its address by DHCP and has no monitor or keyboard. Everything runs over SSH with a key: the PC copies the cross-compiled program to the Pi, starts it and sends commands, and the Pi sends back the object list for every frame plus the video frames for the browser page. The webcam is a standard USB video class (UVC) device, read on the Pi through `/dev/video0`. The USB-serial adapter (3.3 V, TX and RX crossed, its VCC pin not connected) is only for watching the boot messages and is not needed for the demo. The figure is generated by [`docs/make_setup_diagram.py`](docs/make_setup_diagram.py).

## Safety habits used in this lab

- Before writing an SD card: check the device with `lsblk`, then write, then compare with `cmp`. A returned prompt is not proof of a good write.
- Public SSH key only, no passwords on the target (verified on the Zero W image; the Pi 3 image still has `debug-tweaks`, see above).
- Security settings are measured first and only loosened when really needed.

## License

MIT, see [LICENSE](LICENSE).
