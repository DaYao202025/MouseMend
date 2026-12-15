#include "ui_tooltip.h"
#include "ui_dpi.h"

#include <commctrl.h>
#include <string.h>

// One slot per window that carries hints. There are six settings pages, so eight
// would do; twelve costs 96 bytes and removes the question.
#define UI_TOOLTIP_SLOTS 12

// Widest hint before the text wraps, in 96 dpi pixels. A tooltip as wide as the
// screen is a dialog with a border.
#define UI_TOOLTIP_MAX_WIDTH 360

typedef struct
{
	HWND owner;
	HWND tip;
	Language language;
	bool used;
} TooltipSlot;

static TooltipSlot g_slots[UI_TOOLTIP_SLOTS];

// A slot whose tooltip window is gone counts as free: HWND values are reused, so a
// page destroyed without ui_tooltip_destroy must not shadow the next window that
// happens to get the same handle.
static bool slot_alive(const TooltipSlot *slot)
{
	return slot->used && slot->owner && IsWindow(slot->tip);
}

static TooltipSlot *find_slot(HWND owner)
{
	for (int i = 0; i < UI_TOOLTIP_SLOTS; i++)
	{
		if (slot_alive(&g_slots[i]) && g_slots[i].owner == owner)
			return &g_slots[i];
	}

	return NULL;
}

static TooltipSlot *free_slot(HWND owner)
{
	for (int i = 0; i < UI_TOOLTIP_SLOTS; i++)
	{
		if (!slot_alive(&g_slots[i]))
		{
			memset(&g_slots[i], 0, sizeof(g_slots[i]));
			g_slots[i].owner = owner;
			return &g_slots[i];
		}
	}

	return NULL;
}

void ui_tooltip_destroy(HWND owner)
{
	for (int i = 0; i < UI_TOOLTIP_SLOTS; i++)
	{
		if (g_slots[i].used && g_slots[i].owner == owner)
		{
			if (IsWindow(g_slots[i].tip))
				DestroyWindow(g_slots[i].tip);

			memset(&g_slots[i], 0, sizeof(g_slots[i]));
			return;
		}
	}
}

bool ui_tooltip_attach(HWND owner, const UiTooltipSpec *specs, int count)
{
	if (!owner || !specs || count <= 0)
		return false;

	Language language = language_get();
	TooltipSlot *slot = find_slot(owner);

	// Already built for this language: the pages call this from load(), which runs
	// on every refresh.
	if (slot && slot->language == language)
		return true;

	if (slot)
	{
		if (IsWindow(slot->tip))
			DestroyWindow(slot->tip);

		slot->tip = NULL;
	}
	else
	{
		slot = free_slot(owner);

		if (!slot)
			return false;
	}

	// No owner window passed to CreateWindowEx: the tooltip outlives the page only
	// until ui_tooltip_destroy, which every page calls from WM_DESTROY. Owning it
	// would tie its lifetime to the page implicitly, which reads as "it just works"
	// until a page is recreated and the slot still points at the old handle.
	HWND tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
							   WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
							   CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
							   NULL, NULL, NULL, NULL);

	if (!tip)
	{
		memset(slot, 0, sizeof(*slot));
		return false;
	}

	slot->tip = tip;
	slot->language = language;

	SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, (LPARAM)ui_dpi_scale(UI_TOOLTIP_MAX_WIDTH));

	for (int i = 0; i < count; i++)
	{
		const wchar_t *text = lang_str(specs[i].text);
		int span = (specs[i].span > 0) ? specs[i].span : 1;

		for (int step = 0; step < span; step++)
		{
			HWND control = GetDlgItem(owner, specs[i].control_id + step);

			if (!control)
				continue;

			TOOLINFOW info;
			memset(&info, 0, sizeof(info));

			info.cbSize = sizeof(info);
			info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
			info.hwnd = owner;
			info.uId = (UINT_PTR)control;
			info.lpszText = (LPWSTR)text;

			SendMessageW(tip, TTM_ADDTOOLW, 0, (LPARAM)&info);
		}
	}

	return true;
}
