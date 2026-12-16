#!/bin/sh
# Opens a time-limited Bluetooth pairing window after boot (LAB ONLY).
# While open, the Pi is discoverable and pairable without a PIN (Just Works),
# so anyone in range could pair. Devices that pair are marked trusted, so they
# can reconnect later without the window. SSH stays key-only.
#
# Settings (via /etc/default/bt-pair-window):
#   PAIR_WINDOW=600   seconds the window stays open; 0 = do not open at all

PAIR_WINDOW="${PAIR_WINDOW:-600}"

# Seconds since boot (monotonic). Wall-clock time is useless here: the Pi has no
# RTC and NTP steps the clock by months to years shortly after boot, which used to
# close the window at that moment.
uptime_s() {
    read -r up _ < /proc/uptime
    echo "${up%.*}"
}

if [ "$PAIR_WINDOW" -le 0 ]; then
    echo "bt-pair-window: disabled (PAIR_WINDOW=$PAIR_WINDOW)"
    exit 0
fi

# hciuart attaches the controller a few seconds after boot; wait for hci0.
tries=0
while [ ! -e /sys/class/bluetooth/hci0 ] && [ "$tries" -lt 60 ]; do
    tries=$((tries + 1)); sleep 1
done
if [ ! -e /sys/class/bluetooth/hci0 ]; then
    echo "bt-pair-window: no hci0 after 60 s (hciuart.service?)"
    exit 1
fi

bluetoothctl power on
bluetoothctl pairable on
bluetoothctl discoverable on
echo "bt-pair-window: OPEN for ${PAIR_WINDOW}s as '$(hostname)'"

end=$(( $(uptime_s) + PAIR_WINDOW ))
while [ "$(uptime_s)" -lt "$end" ]; do
    # bluetoothd's own DiscoverableTimeout (180 s) or a failed pairing attempt can
    # switch discoverable off early: re-assert it while the window is open.
    if ! bluetoothctl show | grep -q "Discoverable: yes"; then
        bluetoothctl discoverable on >/dev/null
    fi
    for mac in $(bluetoothctl devices Paired | awk '{print $2}'); do
        if ! bluetoothctl info "$mac" | grep -q "Trusted: yes"; then
            bluetoothctl trust "$mac" >/dev/null && echo "bt-pair-window: paired and trusted $mac"
        fi
    done
    sleep 3
done

bluetoothctl discoverable off
bluetoothctl pairable off
echo "bt-pair-window: closed; trusted devices: $(bluetoothctl devices Trusted | awk '{print $2}' | tr '\n' ' ')"
