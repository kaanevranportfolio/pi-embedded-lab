SUMMARY = "Backup link: USB gadget Ethernet on the OTG port (10.55.0.1, DHCP server)"
DESCRIPTION = "Needs ENABLE_DWC2_PERIPHERAL = 1 and CMDLINE_RNDIS with modules-load=dwc2,g_ether in local.conf."
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://usb0.network"
S = "${WORKDIR}"

RRECOMMENDS:${PN} = "kernel-module-dwc2 kernel-module-g-ether"

do_install() {
    install -d ${D}${sysconfdir}/systemd/network
    install -m 0644 ${WORKDIR}/usb0.network ${D}${sysconfdir}/systemd/network/
}
