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
#ifdef BLIP_PSP
#include <pspiofilemgr.h>
#endif
#include "dd_gfx.h"
#include "ben_debug.h"
#include "config.h"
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
bool fullscreen = false; // THIS IS UGLY AS FUCK. WAY TOO MANY GLOBALS


void load_BB3_config(const char * cfg_file)
{
#ifdef BLIP_PSP
	// Open the file explicitly to verify real PSP filesystem access. We do not
	// apply the PC's keyboard aliases on PSP; handheld control defaults remain.
	const SceUID cfgFd = sceIoOpen(cfg_file, PSP_O_RDONLY, 0777);
	debug << "PSP config: sceIoOpen('" << cfg_file << "') returned " << cfgFd << "\n";
	if (cfgFd >= 0) {
		const int closeResult = sceIoClose(cfgFd);
		debug << "PSP config: sceIoClose returned " << closeResult
		      << "; PSP control defaults retained\n";
	} else {
		debug << "PSP config: file could not be opened; PSP control defaults retained\n";
	}
	set_default_config(true);
	return;
#else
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

		fclose(fic);
	}

	lang_type = LANG_UK;
#endif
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

		fclose(fic);
	}
}

void set_default_config(bool reset_lang)
{
	if (reset_lang)
		lang_type = LANG_UK;

#ifdef BLIP_PSP
	const unsigned int pspJoy = (1u << 10);
	in.setAlias(ALIAS_P1_UP, pspJoy | JOY_UP);
	in.setAlias(ALIAS_P1_DOWN, pspJoy | JOY_DOWN);
	in.setAlias(ALIAS_P1_LEFT, pspJoy | JOY_LEFT);
	in.setAlias(ALIAS_P1_RIGHT, pspJoy | JOY_RIGHT);
	in.setAlias(ALIAS_P1_FIRE, pspJoy | 2);   // Cross
	in.setAlias(ALIAS_P1_JUMP, pspJoy | 1);   // Circle
	in.setAlias(ALIAS_P1_SUPER, pspJoy | 3);  // Square
#else
	in.setAlias(ALIAS_P1_UP, DIK_UP);
	in.setAlias(ALIAS_P1_DOWN, DIK_DOWN);
	in.setAlias(ALIAS_P1_LEFT, DIK_LEFT);
	in.setAlias(ALIAS_P1_RIGHT, DIK_RIGHT);
	in.setAlias(ALIAS_P1_FIRE, DIK_LCONTROL);
	in.setAlias(ALIAS_P1_JUMP, DIK_LMENU);
	in.setAlias(ALIAS_P1_SUPER, DIK_SPACE);
#endif

	in.setAlias(ALIAS_P2_UP, DIK_Q);
	in.setAlias(ALIAS_P2_DOWN, DIK_S);
	in.setAlias(ALIAS_P2_LEFT, DIK_D);
	in.setAlias(ALIAS_P2_RIGHT, DIK_F);
	in.setAlias(ALIAS_P2_FIRE, DIK_TAB);
	in.setAlias(ALIAS_P2_JUMP, DIK_G);
	in.setAlias(ALIAS_P2_SUPER, DIK_H);
}
