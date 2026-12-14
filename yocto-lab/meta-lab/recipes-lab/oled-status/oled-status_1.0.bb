SUMMARY = "Shows system status (IP addresses, uptime, temperature, RAM, ro/rw) on an SH1106 128x64 I2C OLED"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://oled_status.c file://oled-status.service"
S = "${WORKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "oled-status.service"
SYSTEMD_AUTO_ENABLE = "enable"

# i2c-dev may be built into the kernel (then it has no package): recommend, do not depend.
RRECOMMENDS:${PN} = "kernel-module-i2c-dev"

do_compile() {
    ${CC} ${CFLAGS} ${LDFLAGS} -Wall -Wextra -O2 oled_status.c -o oled_status
}

do_install() {
    install -d ${D}${bindir} ${D}${systemd_system_unitdir}
    install -m 0755 oled_status ${D}${bindir}/oled_status
    install -m 0644 ${WORKDIR}/oled-status.service ${D}${systemd_system_unitdir}/
}
