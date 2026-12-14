# Writes /etc/lab-ap/hostapd.conf (WPA2-PSK access point) into the image.
# Set in local.conf (never commit the passphrase):
#   LAB_WIFI_SSID = "zerow-lab"
#   LAB_WIFI_PSK = "8 to 63 characters"
#   LAB_WIFI_COUNTRY = "TR"
LAB_WIFI_SSID ?= "zerow-lab"
LAB_WIFI_PSK ?= ""
LAB_WIFI_COUNTRY ?= "TR"
LAB_WIFI_CHANNEL ?= "6"
ROOTFS_POSTPROCESS_COMMAND += "install_wifi_ap_conf "

install_wifi_ap_conf() {
    psk='${LAB_WIFI_PSK}'
    if [ ${#psk} -lt 8 ] || [ ${#psk} -gt 63 ]; then
        bbfatal "LAB_WIFI_PSK must be 8-63 characters: set it in local.conf"
    fi
    install -d -m 0755 ${IMAGE_ROOTFS}${sysconfdir}/lab-ap
    cat > ${IMAGE_ROOTFS}${sysconfdir}/lab-ap/hostapd.conf <<HAPD
interface=wlan0
driver=nl80211
ssid=${LAB_WIFI_SSID}
country_code=${LAB_WIFI_COUNTRY}
ieee80211d=1
hw_mode=g
channel=${LAB_WIFI_CHANNEL}
ieee80211n=1
wmm_enabled=1
auth_algs=1
wpa=2
wpa_key_mgmt=WPA-PSK
rsn_pairwise=CCMP
wpa_passphrase=${LAB_WIFI_PSK}
HAPD
    chmod 0600 ${IMAGE_ROOTFS}${sysconfdir}/lab-ap/hostapd.conf
}
