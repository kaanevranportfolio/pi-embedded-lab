# Installs one public SSH key for root into the image.
# Set the key in local.conf (never commit it):
#   LAB_SSH_PUBKEY = "ssh-ed25519 AAAA... comment"
LAB_SSH_PUBKEY ?= ""
ROOTFS_POSTPROCESS_COMMAND += "install_ssh_key "

install_ssh_key() {
    if [ -z "${LAB_SSH_PUBKEY}" ]; then
        bbfatal "LAB_SSH_PUBKEY is empty: set it in local.conf (see local.conf.sample)"
    fi
    # Use root's real home from the image's passwd. ROOT_HOME says /home/root, but
    # base-passwd ships /root, so a key in /home/root is never read by dropbear.
    roothome=$(awk -F: '$1 == "root" { print $6 }' ${IMAGE_ROOTFS}/etc/passwd)
    if [ -z "$roothome" ]; then
        bbfatal "sshkey: no root entry in ${IMAGE_ROOTFS}/etc/passwd"
    fi
    install -d -m 700 ${IMAGE_ROOTFS}$roothome/.ssh
    echo "${LAB_SSH_PUBKEY}" > ${IMAGE_ROOTFS}$roothome/.ssh/authorized_keys
    chmod 600 ${IMAGE_ROOTFS}$roothome/.ssh/authorized_keys
}
