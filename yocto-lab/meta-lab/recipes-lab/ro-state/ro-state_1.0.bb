SUMMARY = "Persistent state on /data for a read-only root (dropbear host key, BlueZ bonds) and a small RAM journal"
DESCRIPTION = "With IMAGE_FEATURES read-only-rootfs, /var/lib lives in RAM. This binds /data/dropbear and \
/data/bluetooth into the services that need them, caps journald at 16 MB of RAM, and points timesyncd at the lab PC (no RTC, no internet)."
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = " \
    file://99-lab-ram.conf \
    file://lab-data.conf \
    file://bluetooth-data.conf \
    file://dropbear-data.conf \
    file://dropbearkey-data.conf \
    file://60-lab-ntp.conf \
"
S = "${WORKDIR}"

do_install() {
    install -d ${D}${sysconfdir}/systemd/journald.conf.d ${D}${sysconfdir}/tmpfiles.d
    install -m 0644 ${WORKDIR}/99-lab-ram.conf ${D}${sysconfdir}/systemd/journald.conf.d/
    install -m 0644 ${WORKDIR}/lab-data.conf ${D}${sysconfdir}/tmpfiles.d/

    install -d ${D}${sysconfdir}/systemd/system/bluetooth.service.d
    install -m 0644 ${WORKDIR}/bluetooth-data.conf ${D}${sysconfdir}/systemd/system/bluetooth.service.d/50-data.conf
    install -d ${D}${sysconfdir}/systemd/system/dropbear@.service.d ${D}${sysconfdir}/systemd/system/dropbearkey.service.d
    install -m 0644 ${WORKDIR}/dropbear-data.conf ${D}${sysconfdir}/systemd/system/dropbear@.service.d/50-data.conf
    install -m 0644 ${WORKDIR}/dropbearkey-data.conf ${D}${sysconfdir}/systemd/system/dropbearkey.service.d/50-data.conf
    install -d ${D}${sysconfdir}/systemd/timesyncd.conf.d
    install -m 0644 ${WORKDIR}/60-lab-ntp.conf ${D}${sysconfdir}/systemd/timesyncd.conf.d/
    install -d ${D}/data
}
FILES:${PN} += "/data"
