// SPDX-License-Identifier: GPL-2.0
/*
 * panel-auo-a030vvn01.c
 *
 * Out-of-tree DRM panel driver for the AUO A030VVN01 3.0" 640x480 DPI panel
 * used by the Retroflag GPi Case 2 (CM4).
 *
 * Replica del parche de Recalbox a panel-simple.c, pero como driver DEDICADO
 * y standalone, porque panel-simple es built-in (=y) y no se puede reemplazar.
 * panel-simple NO conoce el compatible "auo,a030vvn01", asi que solo ESTE
 * modulo lo reclama: no hay conflicto de compatible.
 *
 * API DRM verificada contra raspberrypi/linux rpi-6.12.y:
 *  - devm_drm_panel_alloc() NO existe -> devm_kzalloc + drm_panel_init + drm_panel_add
 *  - drm_panel_funcs.get_modes(panel, connector)
 *  - .remove (platform_driver) devuelve void
 *  - get_modes fija bus_format / bus_flags / bpc via connector->display_info
 *
 * Kernel objetivo: 6.12.93+rpt-rpi-v8 (arm64).
 */

#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/media-bus-format.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_connector.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

/*
 * Modo fijo derivado de los timings TIPICOS del panel (Recalbox display_timing):
 *   pixelclock typ  : 24.000 MHz  -> .clock = 24000 (kHz)
 *   hactive 640, hfront-porch 41, hsync-len 40, hback-porch 41
 *     hsync_start = 640 + 41        = 681
 *     hsync_end   = 681 + 40        = 721
 *     htotal      = 721 + 41        = 762
 *   vactive 480, vfront-porch 18, vsync-len 9, vback-porch 18
 *     vsync_start = 480 + 18        = 498
 *     vsync_end   = 498 + 9         = 507
 *     vtotal      = 507 + 18        = 525
 *   refresh ~= 24000000 / (762 * 525) ~= 60.0 Hz
 *   flags: NHSYNC | NVSYNC  (HSYNC_LOW | VSYNC_LOW)
 */
static const struct drm_display_mode a030vvn01_mode = {
	.clock		= 24000,
	.hdisplay	= 640,
	.hsync_start	= 681,
	.hsync_end	= 721,
	.htotal		= 762,
	.vdisplay	= 480,
	.vsync_start	= 498,
	.vsync_end	= 507,
	.vtotal		= 525,
	.width_mm	= 60,
	.height_mm	= 45,
	.flags		= DRM_MODE_FLAG_NHSYNC | DRM_MODE_FLAG_NVSYNC,
};

struct a030vvn01 {
	struct drm_panel	base;
	struct device		*dev;
	struct regulator	*supply;	/* opcional (power-supply) */
	struct gpio_desc	*enable_gpio;	/* opcional (enable-gpios) */
	bool			prepared;
	bool			enabled;
};

static inline struct a030vvn01 *to_a030vvn01(struct drm_panel *panel)
{
	return container_of(panel, struct a030vvn01, base);
}

static int a030vvn01_unprepare(struct drm_panel *panel)
{
	struct a030vvn01 *p = to_a030vvn01(panel);

	if (!p->prepared)
		return 0;

	if (p->enable_gpio)
		gpiod_set_value_cansleep(p->enable_gpio, 0);

	if (p->supply)
		regulator_disable(p->supply);

	p->prepared = false;

	return 0;
}

static int a030vvn01_prepare(struct drm_panel *panel)
{
	struct a030vvn01 *p = to_a030vvn01(panel);
	int ret;

	if (p->prepared)
		return 0;

	if (p->supply) {
		ret = regulator_enable(p->supply);
		if (ret < 0) {
			dev_err(p->dev, "failed to enable supply: %d\n", ret);
			return ret;
		}
	}

	if (p->enable_gpio) {
		gpiod_set_value_cansleep(p->enable_gpio, 1);
		/* breve estabilizacion de la alimentacion del panel */
		usleep_range(10000, 12000);
	}

	p->prepared = true;

	return 0;
}

static int a030vvn01_disable(struct drm_panel *panel)
{
	struct a030vvn01 *p = to_a030vvn01(panel);

	if (!p->enabled)
		return 0;

	p->enabled = false;

	return 0;
}

static int a030vvn01_enable(struct drm_panel *panel)
{
	struct a030vvn01 *p = to_a030vvn01(panel);

	if (p->enabled)
		return 0;

	p->enabled = true;

	return 0;
}

static int a030vvn01_get_modes(struct drm_panel *panel,
			       struct drm_connector *connector)
{
	struct a030vvn01 *p = to_a030vvn01(panel);
	struct drm_display_mode *mode;
	/* RGB666 empaquetado en 24 bits, padding en los bits altos (CPADHI) */
	static const u32 bus_format = MEDIA_BUS_FMT_RGB666_1X24_CPADHI;

	mode = drm_mode_duplicate(connector->dev, &a030vvn01_mode);
	if (!mode) {
		dev_err(p->dev, "failed to add display mode\n");
		return -ENOMEM;
	}

	connector->display_info.bpc		= 6;
	connector->display_info.width_mm	= mode->width_mm;
	connector->display_info.height_mm	= mode->height_mm;

	/*
	 * Clave para encender el panel: fijar bus_format + flanco de muestreo del
	 * pixel clock. El overlay generico vc4-kms-dpi-generic NO fija bus_flags,
	 * por eso el panel queda oscuro con el.
	 *
	 * NOTA EMPIRICA: en esta unidad el panel enciende con SAMPLE_POSEDGE.
	 * El parche de Recalbox usa SAMPLE_NEGEDGE; aqui POSEDGE es lo que da imagen.
	 * Si tu panel sale oscuro o con artefactos de fase, prueba el flanco contrario:
	 *   DRM_BUS_FLAG_PIXDATA_SAMPLE_NEGEDGE
	 */
	connector->display_info.bus_flags = DRM_BUS_FLAG_PIXDATA_SAMPLE_POSEDGE;

	drm_display_info_set_bus_formats(&connector->display_info,
					 &bus_format, 1);

	drm_mode_set_name(mode);
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	drm_mode_probed_add(connector, mode);

	return 1;
}

static const struct drm_panel_funcs a030vvn01_funcs = {
	.prepare	= a030vvn01_prepare,
	.unprepare	= a030vvn01_unprepare,
	.enable		= a030vvn01_enable,
	.disable	= a030vvn01_disable,
	.get_modes	= a030vvn01_get_modes,
};

static int a030vvn01_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct a030vvn01 *p;
	int ret;

	p = devm_kzalloc(dev, sizeof(*p), GFP_KERNEL);
	if (!p)
		return -ENOMEM;

	p->dev = dev;
	platform_set_drvdata(pdev, p);

	/* power-supply opcional: si no hay regulador en el DT, seguimos */
	p->supply = devm_regulator_get_optional(dev, "power");
	if (IS_ERR(p->supply)) {
		ret = PTR_ERR(p->supply);
		if (ret == -EPROBE_DEFER)
			return ret;
		p->supply = NULL;
	}

	/* enable-gpios opcional */
	p->enable_gpio = devm_gpiod_get_optional(dev, "enable", GPIOD_OUT_LOW);
	if (IS_ERR(p->enable_gpio))
		return dev_err_probe(dev, PTR_ERR(p->enable_gpio),
				     "failed to get enable GPIO\n");

	/* 6.12: no hay devm_drm_panel_alloc -> init + add manual */
	drm_panel_init(&p->base, dev, &a030vvn01_funcs,
		       DRM_MODE_CONNECTOR_DPI);

	/* backlight opcional via DT (backlight = <&...>) */
	ret = drm_panel_of_backlight(&p->base);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get backlight\n");

	drm_panel_add(&p->base);

	dev_info(dev, "AUO A030VVN01 DPI panel registered (640x480, RGB666_CPADHI)\n");

	return 0;
}

static void a030vvn01_remove(struct platform_device *pdev)
{
	struct a030vvn01 *p = platform_get_drvdata(pdev);

	/* Orden correcto: deshacer el pipeline ANTES de quitar el panel. */
	drm_panel_disable(&p->base);
	drm_panel_unprepare(&p->base);
	drm_panel_remove(&p->base);
}

static const struct of_device_id a030vvn01_of_match[] = {
	{ .compatible = "auo,a030vvn01" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, a030vvn01_of_match);

static struct platform_driver a030vvn01_driver = {
	.driver = {
		.name		= "panel-auo-a030vvn01",
		.of_match_table	= a030vvn01_of_match,
	},
	.probe	= a030vvn01_probe,
	.remove	= a030vvn01_remove,
};
module_platform_driver(a030vvn01_driver);

MODULE_AUTHOR("Retroflag GPi Case 2 DPI panel");
MODULE_DESCRIPTION("AUO A030VVN01 640x480 DPI panel driver (out-of-tree)");
MODULE_LICENSE("GPL v2");