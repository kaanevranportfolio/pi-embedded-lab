SUMMARY = "WiFi access point on the Pi's wlan0 (hostapd + systemd-networkd DHCP server), lab use"
DESCRIPTION = "Network 10.66.0.1/24. The hostapd.conf with SSID and passphrase is written into the image by wifiap.bbclass from LAB_WIFI_SSID / LAB_WIFI_PSK in local.conf, so no passphrase lives in this layer."
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://lab-ap.service file://wlan0.network"
S = "${WORKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "lab-ap.service"
SYSTEMD_AUTO_ENABLE = "enable"

RDEPENDS:${PN} = "hostapd util-linux-rfkill"
# brcmfmac needs a firmware-vendor module (BCM43430/1 on the Zero W asks for "wcc"); ship all three.
RRECOMMENDS:${PN} = "kernel-module-brcmfmac kernel-module-brcmfmac-wcc kernel-module-brcmfmac-cyw kernel-module-brcmfmac-bca kernel-module-cfg80211"

do_install() {
    install -d ${D}${systemd_system_unitdir} ${D}${sysconfdir}/systemd/network ${D}${sysconfdir}/lab-ap
    install -m 0644 ${WORKDIR}/lab-ap.service ${D}${systemd_system_unitdir}/
    install -m 0644 ${WORKDIR}/wlan0.network ${D}${sysconfdir}/systemd/network/
}
FILES:${PN} += "${sysconfdir}/lab-ap"
