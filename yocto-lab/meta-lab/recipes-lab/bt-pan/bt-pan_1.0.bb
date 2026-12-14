SUMMARY = "Bluetooth PAN (NAP) access to the Pi, with a time-limited pairing window (lab only)"
DESCRIPTION = "Bridge pan0 at 10.44.0.1 with a DHCP server (systemd-networkd), bt-network as NAP, \
a NoInputNoOutput agent and a pairing window after boot. Just Works pairing: lab use only."
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = " \
    file://pan0.netdev \
    file://pan0.network \
    file://bt-nap.service \
    file://bt-agent.service \
    file://bt-pair-window.sh \
    file://bt-pair-window.service \
    file://bt-pair-window.default \
"
S = "${WORKDIR}"

inherit systemd

SYSTEMD_SERVICE:${PN} = "bt-nap.service bt-agent.service bt-pair-window.service"
SYSTEMD_AUTO_ENABLE = "enable"

RDEPENDS:${PN} = "bluez5 bluez-tools"
# Recommends, not depends: a module that is built into the kernel has no package.
RRECOMMENDS:${PN} = "kernel-module-bnep kernel-module-bridge kernel-module-hci-uart kernel-module-btbcm"

do_install() {
    install -d ${D}${sysconfdir}/systemd/network
    install -m 0644 ${WORKDIR}/pan0.netdev ${WORKDIR}/pan0.network ${D}${sysconfdir}/systemd/network/

    install -d ${D}${systemd_system_unitdir}
    install -m 0644 ${WORKDIR}/bt-nap.service ${WORKDIR}/bt-agent.service ${WORKDIR}/bt-pair-window.service \
        ${D}${systemd_system_unitdir}/

    install -d ${D}${libexecdir}
    install -m 0755 ${WORKDIR}/bt-pair-window.sh ${D}${libexecdir}/bt-pair-window

    install -d ${D}${sysconfdir}/default
    install -m 0644 ${WORKDIR}/bt-pair-window.default ${D}${sysconfdir}/default/bt-pair-window
}

CONFFILES:${PN} = "${sysconfdir}/default/bt-pair-window"
