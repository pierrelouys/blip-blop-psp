/******************************************************************
*
*
*		--------------
*		  Config.cpp
*		--------------
*
*		Contient toutes les données sur la config
*		et quelques fonctions pour la gérer.
*
*
*		Prosper / LOADED -   V 0.2
*
*
*
******************************************************************/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "dd_gfx.h"
#include "ben_debug.h"
#include "config.h"
#include "bb_diag.h"
#include "input.h"
#include "control_alias.h"
#include "fmod.h"
#include "globals.h"

bool	vSyncOn = true;

int		mem_flag = DDSURF_BEST;
bool	video_buffer_on = true;
bool	mustFixGforceBug = false;

int		lang_type = LANG_UK;

bool	music_on = true;
bool	sound_on = true;

bool	cheat_on = false;

HiScores	hi_scores;

bool	winSet;
bool	fullscreen = false; // Retained for legacy config compatibility.
bool	logging_to_file = false;


static char g_cfg_path[256] = "bb.cfg";

static void remember_cfg_path(const char * cfg_file)
{
	if (cfg_file != NULL && strlen(cfg_file) < sizeof(g_cfg_path))
		strcpy(g_cfg_path, cfg_file);
}

// Settings file: plain text, one "name=value" per line, '#' starts a comment.
// Booleans are 0/1; key bindings are DIK key codes.
struct CfgAlias { const char * name; int alias; };
static const CfgAlias cfg_aliases[] = {
	{"p1_up", ALIAS_P1_UP}, {"p1_down", ALIAS_P1_DOWN}, {"p1_left", ALIAS_P1_LEFT},
	{"p1_right", ALIAS_P1_RIGHT}, {"p1_fire", ALIAS_P1_FIRE}, {"p1_jump", ALIAS_P1_JUMP},
	{"p1_super", ALIAS_P1_SUPER},
	{"p2_up", ALIAS_P2_UP}, {"p2_down", ALIAS_P2_DOWN}, {"p2_left", ALIAS_P2_LEFT},
	{"p2_right", ALIAS_P2_RIGHT}, {"p2_fire", ALIAS_P2_FIRE}, {"p2_jump", ALIAS_P2_JUMP},
	{"p2_super", ALIAS_P2_SUPER}
};

// Save to the path last used by load/save. Call after any setting changes.
void save_BB3_settings()
{
	save_BB3_config(g_cfg_path);
}

void load_BB3_config(const char * cfg_file)
{
	remember_cfg_path(cfg_file);

	// Defaults first; the file only overrides what it contains.
	set_default_config(true);

	FILE * fic = fopen(cfg_file, "r");

	if (fic == NULL) {
		debug << "Cannot find config file. Will use default config.\n";
	} else {
		debug << "Using " << cfg_file << " as configuration file.\n";

		char line[160];
		while (fgets(line, sizeof(line), fic) != NULL) {
			char * p = line;
			while (*p == ' ' || *p == '\t') p++;
			if (*p == '#' || *p == ';' || *p == '\n' || *p == '\r' || *p == '\0')
				continue;
			char * eq = strchr(p, '=');
			if (eq == NULL) continue;
			*eq = '\0';
			char * end = eq;
			while (end > p && (end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';
			const int value = atoi(eq + 1);

			if (!strcmp(p, "vsync")) vSyncOn = (value != 0);
			else if (!strcmp(p, "fullscreen")) fullscreen = (value != 0);
			else if (!strcmp(p, "log_to_file")) logging_to_file = (value != 0);
			else {
				for (unsigned i = 0; i < sizeof(cfg_aliases) / sizeof(cfg_aliases[0]); i++)
					if (!strcmp(p, cfg_aliases[i].name))
						in.setAlias(cfg_aliases[i].alias, value);
			}
		}
		fclose(fic);
	}

	lang_type = LANG_UK;
	BB_SetFileLogging(logging_to_file);
}

void save_BB3_config(const char * cfg_file)
{
	remember_cfg_path(cfg_file);

	FILE * fic = fopen(cfg_file, "w");

	if (fic == NULL) {
		debug << "Cannot save config file.\n";
		BB_DiagPrintf("[BB-DIAG] config: cannot open '%s' for writing\n", cfg_file);
	} else {
		debug << "Saving " << cfg_file << " as configuration file.\n";

		fprintf(fic, "# Blip'n Blop settings (edit freely; booleans are 0/1, keys are DIK codes)\n");
		fprintf(fic, "vsync=%d\n", vSyncOn ? 1 : 0);
		fprintf(fic, "fullscreen=%d\n", fullscreen ? 1 : 0);
		fprintf(fic, "log_to_file=%d\n", logging_to_file ? 1 : 0);
		for (unsigned i = 0; i < sizeof(cfg_aliases) / sizeof(cfg_aliases[0]); i++)
			fprintf(fic, "%s=%d\n", cfg_aliases[i].name, in.getAlias(cfg_aliases[i].alias));

		fclose(fic);
		debug.flush();
	}
}

void set_default_config(bool reset_lang)
{
    logging_to_file = false;
	if (reset_lang)
		lang_type = LANG_UK;

	in.setAlias(ALIAS_P1_UP, DIK_UP);
	in.setAlias(ALIAS_P1_DOWN, DIK_DOWN);
	in.setAlias(ALIAS_P1_LEFT, DIK_LEFT);
	in.setAlias(ALIAS_P1_RIGHT, DIK_RIGHT);
	in.setAlias(ALIAS_P1_FIRE, DIK_LCONTROL);
#if defined(__PSP__)
	in.setAlias(ALIAS_P1_JUMP, DIK_LALT); // PSP: Cross (see Input::update)
#else
	in.setAlias(ALIAS_P1_JUMP, DIK_LMENU);
#endif
	in.setAlias(ALIAS_P1_SUPER, DIK_SPACE);

	in.setAlias(ALIAS_P2_UP, DIK_Q);
	in.setAlias(ALIAS_P2_DOWN, DIK_S);
	in.setAlias(ALIAS_P2_LEFT, DIK_D);
	in.setAlias(ALIAS_P2_RIGHT, DIK_F);
	in.setAlias(ALIAS_P2_FIRE, DIK_TAB);
	in.setAlias(ALIAS_P2_JUMP, DIK_G);
	in.setAlias(ALIAS_P2_SUPER, DIK_H);
}
