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


void load_BB3_config(const char * cfg_file)
{
	FILE *	fic;
	int		a;

	fic = fopen(cfg_file, "rb");

	if (fic == NULL) {
		debug << "Cannot find config file. Will use default config.\n";
		set_default_config(true);
	} else {
		debug << "Using " << cfg_file << " as configuration file.\n";

		fread(&vSyncOn, sizeof(vSyncOn), 1, fic);
		fread(&fullscreen, sizeof(fullscreen), 1, fic);
		fread(&lang_type, sizeof(lang_type), 1, fic);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P1_UP, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P1_DOWN, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P1_LEFT, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P1_RIGHT, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P1_FIRE, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P1_JUMP, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P1_SUPER, a);


		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P2_UP, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P2_DOWN, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P2_LEFT, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P2_RIGHT, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P2_FIRE, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P2_JUMP, a);

		fread(&a, sizeof(a), 1, fic);
		in.setAlias(ALIAS_P2_SUPER, a);

        // Newer config files append this flag. Older files have no trailing
        // byte, and therefore keep logging disabled by default.
        logging_to_file = false;
        if (fread(&logging_to_file, sizeof(logging_to_file), 1, fic) != 1)
            logging_to_file = false;

		fclose(fic);
	}

	lang_type = LANG_UK;
    BB_SetFileLogging(logging_to_file);
}

void save_BB3_config(const char * cfg_file)
{
	FILE *	fic;
	int		a;

	fic = fopen(cfg_file, "wb");

	if (fic == NULL) {
		debug << "Cannot save config file.\n";
	} else {
		debug << "Saving " << cfg_file << " as configuration file.\n";


		fwrite(&vSyncOn, sizeof(vSyncOn), 1, fic);
		fwrite(&fullscreen, sizeof(fullscreen), 1, fic);
		fwrite(&lang_type, sizeof(lang_type), 1, fic);

		a = in.getAlias(ALIAS_P1_UP);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P1_DOWN);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P1_LEFT);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P1_RIGHT);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P1_FIRE);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P1_JUMP);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P1_SUPER);
		fwrite(&a, sizeof(a), 1, fic);


		a = in.getAlias(ALIAS_P2_UP);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P2_DOWN);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P2_LEFT);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P2_RIGHT);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P2_FIRE);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P2_JUMP);
		fwrite(&a, sizeof(a), 1, fic);

		a = in.getAlias(ALIAS_P2_SUPER);
		fwrite(&a, sizeof(a), 1, fic);

        // Append rather than reusing the old fullscreen field so legacy configs
        // do not accidentally turn file logging on.
        fwrite(&logging_to_file, sizeof(logging_to_file), 1, fic);

		fclose(fic);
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
