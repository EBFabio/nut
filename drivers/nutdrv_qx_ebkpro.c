/* EB Elettronica EBKPRO 1-3K / MEC0003 Qx mapping.
 * Deliberately separate from generic Q1 and Megatec protocols.
 * Hardware-validated MegaUSB command profiles only.
 */
#include <math.h>
#include "main.h"
#include "nutdrv_qx.h"
#include "nutdrv_qx_blazer-common.h"
#include "nutdrv_qx_ebkpro.h"

#define EBKPRO_VERSION "EBKPRO 0.01"

/* In an online UPS Q1 reports V/cell; F reports the complete battery
 * nominal voltage.  A 2V nominal cell determines the multiplier.
 * For line-interactive/standby the Q1 value is already the pack voltage.
 * Distinguish UPS type using the Q1 status bit, NOT ups.status=OL.
 */
static int ebkpro_battery_voltage(item_t *item, char *value, const size_t valuelen)
{
	const char *nominal = dstate_getinfo("battery.voltage.nominal");
	char *end;
	double raw, rated, cells;

	raw = strtod(item->value, &end);
	if (end == item->value || *end != '\0' || raw <= 0)
		return -1;

	if (strlen(item->answer) > 42 && item->answer[42] == '0') {
		if (!nominal) {
			upsdebugx(2, "EBKPRO: online battery voltage requires rated F data");
			return -1;
		}
		rated = strtod(nominal, &end);
		if (end == nominal || *end != '\0' || rated <= 0)
			return -1;
		cells = rated / 2.0;
		snprintf(value, valuelen, "%.2f", raw * cells);
	} else if (strlen(item->answer) > 42 && item->answer[42] == '1') {
		snprintf(value, valuelen, "%.2f", raw);
	} else {
		return -1;
	}
	return 0;
}

/* F is optional on some MEC0003 firmware versions.  Reject empty or
 * all-zero rated values instead of publishing non-existent nominal data.
 * This only changes reporting, never the USB request or the UPS state.
 */
static int ebkpro_positive_rating(item_t *item, char *value, const size_t valuelen)
{
	const char *p = item->value;
	char *end;
	double rating;

	rating = strtod(p, &end);
	if (end == p || rating <= 0.0 || !isfinite(rating))
		return -1;
	while (*end == ' ' || *end == '\t')
		end++;
	if (*end != '\0')
		return -1;
	snprintf(value, valuelen, "%s", item->value);
	return 0;
}

static item_t ebkpro_qx2nut[] = {
	/*
	 * > [F\r]
	 * < [#220.0 000 024.0 50.0\r]
	 *    0123456789012345678901
	 *    0         1         2
	 */

	{ "input.voltage.nominal",	0,	NULL,	"F\r",	"",	22,	'#',	"",	1,	5,	"%.0f",	QX_FLAG_STATIC,	NULL,	NULL,	ebkpro_positive_rating },
	{ "input.current.nominal",	0,	NULL,	"F\r",	"",	22,	'#',	"",	7,	9,	"%.1f",	QX_FLAG_STATIC,	NULL,	NULL,	ebkpro_positive_rating },
	{ "battery.voltage.nominal",	0,	NULL,	"F\r",	"",	22,	'#',	"",	11,	15,	"%.1f",	QX_FLAG_STATIC,	NULL,	NULL,	ebkpro_positive_rating },
	{ "input.frequency.nominal",	0,	NULL,	"F\r",	"",	22,	'#',	"",	17,	20,	"%.0f",	QX_FLAG_STATIC,	NULL,	NULL,	ebkpro_positive_rating },

	/* I is a fixed-width identifier on this family.  Several fields
	 * may be empty; expose only the firmware suffix, when populated.
	 * Do not fabricate manufacturer, model, serial or runtime data.
	 */
	{ "ups.firmware", 0, NULL, "I\r", "", 0, '#', "", 1, 0,
	  "%s", QX_FLAG_STATIC | QX_FLAG_TRIM, NULL, NULL, NULL },

	/*
	 * > [Q1\r]
	 * < [(226.0 195.0 226.0 014 49.0 27.5 30.0 00001000\r]
	 *    01234567890123456789012345678901234567890123456
	 *    0         1         2         3         4
	 */

	{ "input.voltage",		0,	NULL,	"Q1\r",	"",	47,	'(',	"",	1,	5,	"%.1f",	0,	NULL,	NULL,	NULL },
	{ "input.voltage.fault",	0,	NULL,	"Q1\r",	"",	47,	'(',	"",	7,	11,	"%.1f",	0,	NULL,	NULL,	NULL },
	{ "output.voltage",		0,	NULL,	"Q1\r",	"",	47,	'(',	"",	13,	17,	"%.1f",	0,	NULL,	NULL,	NULL },
	{ "ups.load",			0,	NULL,	"Q1\r",	"",	47,	'(',	"",	19,	21,	"%.0f",	0,	NULL,	NULL,	NULL },
	{ "input.frequency",		0,	NULL,	"Q1\r",	"",	47,	'(',	"",	23,	26,	"%.1f",	0,	NULL,	NULL,	NULL },
	{ "battery.voltage",		0,	NULL,	"Q1\r",	"",	47,	'(',	"",	28,	31,	"%.2f",	0,	NULL,	NULL,	ebkpro_battery_voltage },
	{ "ups.temperature",		0,	NULL,	"Q1\r",	"",	47,	'(',	"",	33,	36,	"%.1f",	0,	NULL,	NULL,	NULL },
	/* Status bits */
	{ "ups.status",			0,	NULL,	"Q1\r",	"",	47,	'(',	"",	38,	38,	NULL,	QX_FLAG_QUICK_POLL,	NULL,	NULL,	blazer_process_status_bits },	/* Utility Fail (Immediate) */
	{ "ups.status",			0,	NULL,	"Q1\r",	"",	47,	'(',	"",	39,	39,	NULL,	QX_FLAG_QUICK_POLL,	NULL,	NULL,	blazer_process_status_bits },	/* Battery Low */
	{ "ups.status",			0,	NULL,	"Q1\r",	"",	47,	'(',	"",	40,	40,	NULL,	QX_FLAG_QUICK_POLL,	NULL,	NULL,	blazer_process_status_bits },	/* Bypass/Boost or Buck Active */
	{ "ups.alarm",			0,	NULL,	"Q1\r",	"",	47,	'(',	"",	41,	41,	NULL,	0,			NULL,	NULL,	blazer_process_status_bits },	/* UPS Failed */
	{ "ups.type",			0,	NULL,	"Q1\r",	"",	47,	'(',	"",	42,	42,	"%s",	QX_FLAG_STATIC,		NULL,	NULL,	blazer_process_status_bits },	/* UPS Type */
	{ "ups.status",			0,	NULL,	"Q1\r",	"",	47,	'(',	"",	43,	43,	NULL,	QX_FLAG_QUICK_POLL,	NULL,	NULL,	blazer_process_status_bits },	/* Test in Progress */
	{ "ups.status",			0,	NULL,	"Q1\r",	"",	47,	'(',	"",	44,	44,	NULL,	QX_FLAG_QUICK_POLL,	NULL,	NULL,	blazer_process_status_bits },	/* Shutdown Active */
	{ "ups.beeper.status",		0,	NULL,	"Q1\r",	"",	47,	'(',	"",	45,	45,	"%s",	0,			NULL,	NULL,	blazer_process_status_bits },	/* Beeper status */


	/* The separate MegaUSB BL read reports BL<percent>, e.g. BL100. */
	{ "battery.charge", 0, NULL, "BL\r", "", 5, 'B', "", 2, 4, "%.0f", 0, NULL, NULL, NULL },

	/* Only commands validated for the MegaUSB transport are exposed.
	 * No cancel-shutdown, generic load.on/off, or unverified delay ranges.
	 */
	{ "beeper.toggle", 0, NULL, "Q\r", "", 0, 0, "", 0, 0, NULL, QX_FLAG_CMD, NULL, NULL, NULL },
	{ "test.battery.start.quick", 0, NULL, "T\r", "", 0, 0, "", 0, 0, NULL, QX_FLAG_CMD, NULL, NULL, NULL },
	{ "test.battery.start.deep", 0, NULL, "TL\r", "", 0, 0, "", 0, 0, NULL, QX_FLAG_CMD, NULL, NULL, NULL },
	{ "test.battery.stop", 0, NULL, "CT\r", "", 0, 0, "", 0, 0, NULL, QX_FLAG_CMD, NULL, NULL, NULL },
	{ "test.battery.start", 0, NULL, "T%02d\r", "", 0, 0, "", 0, 0, NULL, QX_FLAG_CMD, NULL, NULL, blazer_process_command },

	/* Fixed physical profiles, not generic parametrized delays. */
	{ "shutdown.stayoff", 0, NULL, "S01R0000\r", "", 0, 0, "", 0, 0, NULL, QX_FLAG_CMD, NULL, NULL, NULL },
	{ "shutdown.return", 0, NULL, "S01R0001\r", "", 0, 0, "", 0, 0, NULL, QX_FLAG_CMD, NULL, NULL, NULL },

	{ NULL, 0, NULL, NULL, "", 0, 0, "", 0, 0, NULL, 0, NULL, NULL, NULL }
};

/* Retry optional static information after the device settles.
 * Times are elapsed seconds after the first update: 5, 10, 20, 60.
 * F and I stop independently once their fields are available.
 * No operational commands are sent by this recovery path.
 */
void ebkpro_retry_optional_info(time_t now)
{
	static const unsigned int retry_seconds[] = { 5, 10, 20, 60 };
	static time_t start_time = 0;
	static size_t next_retry = 0;
	static const char * const rating_names[] = {
		"input.voltage.nominal", "input.current.nominal",
		"battery.voltage.nominal", "input.frequency.nominal"
	};
	size_t i;
	item_t *item;
	int need_f = 0, need_i = 0;

	if (start_time == 0) {
		start_time = now;
		return;
	}
	if (next_retry >= sizeof(retry_seconds) / sizeof(retry_seconds[0])
	 || now < start_time
	 || difftime(now, start_time) < retry_seconds[next_retry])
		return;
	next_retry++;

	for (i = 0; i < sizeof(rating_names) / sizeof(rating_names[0]); ++i) {
		if (!dstate_getinfo(rating_names[i])) {
			need_f = 1;
			break;
		}
	}
	need_i = !dstate_getinfo("ups.firmware");

	if (need_f) {
		/* Use the normal item processing and positive-value validation.
		 * Individual fields are only published if valid. */
		for (i = 0; i < sizeof(rating_names) / sizeof(rating_names[0]); ++i) {
			if (dstate_getinfo(rating_names[i]))
				continue;
			item = find_nut_info(rating_names[i], 0, 0);
			if (item && qx_process(item, NULL) == 0)
				ups_infoval_set(item);
			if (item) {
				memset(item->answer, 0, sizeof(item->answer));
				memset(item->value, 0, sizeof(item->value));
			}
		}
	}
	if (need_i) {
		item = find_nut_info("ups.firmware", 0, 0);
		if (item && qx_process(item, NULL) == 0)
			ups_infoval_set(item);
		if (item) {
			memset(item->answer, 0, sizeof(item->answer));
			memset(item->value, 0, sizeof(item->value));
		}
	}
	upsdebugx(2, "EBKPRO: optional F/I retry at %u seconds", retry_seconds[next_retry - 1]);
}

/* Never probe arbitrary Q1 devices as EBKPRO, especially via serial:
 * the shared VID:PID is not sufficient and MegaUSB needs explicit selection.
 */
static int ebkpro_claim(void)
{
	const char *selected = getval("subdriver");
	if (!selected || strcasecmp(selected, "ebkpro"))
		return 0;
	return blazer_claim_light();
}

static void ebkpro_initups(void)
{
	blazer_initups(ebkpro_qx2nut);
}

subdriver_t ebkpro_subdriver = {
	EBKPRO_VERSION,
	ebkpro_claim,
	ebkpro_qx2nut,
	ebkpro_initups,
	NULL,
	blazer_makevartable,
	"ACK",
	NULL,
#ifdef TESTING
	NULL,
#endif
};
