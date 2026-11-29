################################################################################
#
# inkos
#
################################################################################

INKOS_VERSION = 0.1.0
INKOS_SITE = $(BR2_EXTERNAL_INKOS_PATH)/../..
INKOS_SITE_METHOD = local
INKOS_CONF_OPTS = \
	-DINK_BUILD_SIM=OFF \
	-DINK_BUILD_TESTS=OFF \
	-DINK_FONT_PACKS="$(call qstrip,$(BR2_PACKAGE_INKOS_FONT_PACKS))"

$(eval $(cmake-package))
