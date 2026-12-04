/* EB Elettronica EBKPRO 1-3K / MEC0003 Qx mapping.
 * Deliberately separate from generic Q1 and Megatec protocols.
 * Hardware-validated MegaUSB command profiles only.
 */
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

static item_t ebkpro_qx2nut[] = {
	/*
	 * > [F\r]
	 * < [#220.0 000 024.0 50.0\r]
	 *    0123456789012345678901
	 *    0         1         2
	 */

	{ "input.voltage.nominal",	0,	NULL,	"F\r",	"",	22,	'#',	"",	1,	5,	"%.0f",	QX_FLAG_STATIC,	NULL,	NULL,	NULL },
	{ "input.current.nominal",	0,	NULL,	"F\r",	"",	22,	'#',	"",	7,	9,	"%.1f",	QX_FLAG_STATIC,	NULL,	NULL,	NULL },
	{ "battery.voltage.nominal",	0,	NULL,	"F\r",	"",	22,	'#',	"",	11,	15,	"%.1f",	QX_FLAG_STATIC,	NULL,	NULL,	NULL },
	{ "input.frequency.nominal",	0,	NULL,	"F\r",	"",	22,	'#',	"",	17,	20,	"%.0f",	QX_FLAG_STATIC,	NULL,	NULL,	NULL },

	/*
	 * Common Qx protocols might only return ups.firmware here:
	 *
	 * > [I\r]
	 * < [#-------------   ------     VT12046Q  \r]
	 *    012345678901234567890123456789012345678
	 *    0         1         2         3
	 *
	 *  Megatec IC adds serial/runtime support function into the response:
	 *
	 *  pc->ups:
	 * > [I\r]
	 *  ups->pc:
	 * < [#MegaTecabcedfhi k130v12345 v3.400000\r]
	 *    01234567890123456789012345678901234567
	 *    0         1         2         3
	 * where:
	 *  device.mfr=MegaTec
	 *  ups.serial=abcedfhi
	 *  device.model=k130v
	 *  battery.runtime=12345
	 *  ups.firmware=v3.400000
	 *
	 * NOTE: Per example above, this reply is 38 bytes
	 *  long (including '\r') not 39 as in other dialects
	 *  and the mappings below; which part is wrong - the
	 *  example or code? The "answer_len" field should be
	 *  about "expected min length of answer" so 38 here
	 * should cover both variants.
	 */
	{ "device.mfr",			0,	NULL,	"I\r",	"",	38,	'#',	"",	1,	7,	"%s",	QX_FLAG_STATIC | QX_FLAG_TRIM,	NULL,	NULL,	NULL },	/* Shorter field than in other dialects */
	{ "ups.serial",			0,	NULL,	"I\r",	"",	38,	'#',	"",	8,	15,	"%s",	0,	NULL,	NULL,	NULL },	/* Megatec IC adds "ups.serial" support function */
	{ "device.model",		0,	NULL,	"I\r",	"",	38,	'#',	"",	17,	21,	"%s",	QX_FLAG_STATIC | QX_FLAG_TRIM,	NULL,	NULL,	NULL },	/* Shorter field than in other dialects */
	{ "battery.runtime",		0,	NULL,	"I\r",	"",	38,	'#',	"",	22,	26,	"%s",	QX_FLAG_TRIM,	NULL,	NULL,	NULL },	/* Megatec IC adds "ups.runtime" support function */

	/* Notes:
	 * 1) Per example above, this should end at 36 not 37 as in other dialects;
	 *    we say 0 to go to end of line, wherever that is in fact;
	 * 2) The QX_FLAG_ABSENT allows the driver init to not ignore devices which
	 *    return all-spaces here, and the driver trims that - and treats the
	 *    absent version immediately as the lack of protocol support. The effect
	 *    should be similar to specifying "novendor" which bypasses the query
	 *    altogether. TOTHINK: Set a default like "UNKNOWN"? [#3436]
	 */
	{ "ups.firmware",		0,	NULL,	"I\r",	"",	38,	'#',	"",	28,	0,	"%s",	QX_FLAG_STATIC | QX_FLAG_TRIM | QX_FLAG_ABSENT,	NULL,	NULL,	NULL },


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

static void ebkpro_initups(void)
{
	blazer_initups(ebkpro_qx2nut);
}

subdriver_t ebkpro_subdriver = {
	EBKPRO_VERSION,
	blazer_claim_light,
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
