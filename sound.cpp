/******************************************************************
*
*
*		----------------
*		  Sound.cpp
*		----------------
*
*
*		Classe "Sound" pour gérer les sons
*
*
*		Prosper / LOADED -   V 0.1
*
*
*
******************************************************************/


//-----------------------------------------------------------------------------
//		Protection pour éviter de déclarer 'dsound' 2 fois (1 fois dans le .h)
//-----------------------------------------------------------------------------

#define BENSOUND_CPP_FILE

//-----------------------------------------------------------------------------
//		Headers
//-----------------------------------------------------------------------------

#include <fcntl.h>
#include <cstdio>
#include <cstdlib>
#include "ben_debug.h"
#include "bb_diag.h"
#include "sound.h"


//-----------------------------------------------------------------------------
//		Constructeur
//-----------------------------------------------------------------------------

Sound::Sound() : sample(NULL), channel(-1), cpt_loop(0), bank_offset_(0), bank_size_(0)
{
}

//-----------------------------------------------------------------------------
//		Constructeur
//-----------------------------------------------------------------------------

Sound::~Sound()
{
	close();
}

//-----------------------------------------------------------------------------
// Nom: Sound::load(const char * fic, int n)
// Desc: Load un fichier .WAV de nom 'fic'. Ce fichier peut être joué
//		 simultanément 'n' fois. Remarque : il prend également 'n' fois
//		 sa taille en mémoire !!!
//-----------------------------------------------------------------------------

bool Sound::load(const char * fic)
{
	close();
	bank_filename_.clear();
	bank_size_ = 0;
	sample = FSOUND_Sample_Load(FSOUND_FREE, fic, FSOUND_LOOP_OFF, 0);

	if (sample == NULL)
		return false;

	return true;
}

//-----------------------------------------------------------------------------
// Nom: Sound::load(void * ptr, int n)
// Desc: Load un fichier .WAV de nom 'fic'. Le fichier est déjà ouvert
//		 et son contenu copié en mémoire
//-----------------------------------------------------------------------------

bool Sound::loadFromMem(void * ptr, int taille)
{
	close();
	bank_filename_.clear();
	bank_size_ = 0;
	sample = FSOUND_Sample_Load(FSOUND_FREE, (char*)ptr, FSOUND_LOADMEMORY | FSOUND_LOOP_OFF, taille);

	if (sample == NULL) {
		debug << "Sound::loadFromMem\n";
		return false;
	}

	channel = -1;
	cpt_loop = 0;

	return true;
}



// Store the location of a WAV embedded in an .sfx bank. The PCM is not decoded
// until the effect is first played, avoiding loading every effect during a
// mission's loading screen.
bool Sound::loadFromFileRange(const char * filename, long offset, int taille)
{
	close();
	if (!filename || offset < 0 || taille <= 0) return false;
	bank_filename_ = filename;
	bank_offset_ = offset;
	bank_size_ = taille;
	channel = -1;
	cpt_loop = 0;
	return true;
}

bool Sound::ensureLoaded()
{
	if (sample) return true;
	if (bank_filename_.empty() || bank_size_ <= 0) return false;
	BB_DiagPrintf("[BB-DIAG] audio.sfx: decode begin path='%s' offset=%ld bytes=%d\n", bank_filename_.c_str(), bank_offset_, bank_size_);
	FILE *f = fopen(bank_filename_.c_str(), "rb");
	if (!f) return false;
	if (fseek(f, bank_offset_, SEEK_SET) != 0) { fclose(f); return false; }
	void *bytes = malloc((size_t)bank_size_);
	if (!bytes) { fclose(f); return false; }
	const size_t got = fread(bytes, 1, (size_t)bank_size_, f);
	fclose(f);
	if (got != (size_t)bank_size_) { free(bytes); return false; }
	sample = FSOUND_Sample_Load(FSOUND_FREE, (char*)bytes,
	                            FSOUND_LOADMEMORY | FSOUND_LOOP_OFF, bank_size_);
	free(bytes);
	if (!sample) {
		BB_DiagPrintf("[BB-DIAG] audio.sfx: decode failed path='%s' offset=%ld bytes=%d\n", bank_filename_.c_str(), bank_offset_, bank_size_);
		debug << "Sound::ensureLoaded() failed for " << bank_filename_
		      << " at " << bank_offset_ << " size " << bank_size_ << "\n";
		return false;
	}
	BB_DiagPrintf("[BB-DIAG] audio.sfx: decode complete path='%s' offset=%ld bytes=%d sample=%p\n", bank_filename_.c_str(), bank_offset_, bank_size_, (void*)sample);
	return true;
}

void Sound::unloadIfFinished()
{
	if (!sample) return;
	if (channel >= 0 && FSOUND_IsPlayingSample(channel, sample)) return;
	// File-backed effects are decoded on demand and discarded once playback
	// finishes. Legacy explicitly loaded samples retain their prior behavior.
	if (bank_filename_.empty()) return;
	BB_DiagPrintf("[BB-DIAG] audio.sfx: unload path='%s' offset=%ld bytes=%d sample=%p\n", bank_filename_.c_str(), bank_offset_, bank_size_, (void*)sample);
	FSOUND_Sample_Free(sample);
	sample = NULL;
	channel = -1;
	cpt_loop = 0;
}

//-----------------------------------------------------------------------------
// Nom: Sound::play(int flags)
// Desc: Joue le son avec des drapeaux
//-----------------------------------------------------------------------------

void Sound::play(int flags)
{
	if (!ensureLoaded()) return;
	if (flags & SOUND_LOOP) {
		FSOUND_Sample_SetLoopMode(sample, FSOUND_LOOP_NORMAL);

		if (cpt_loop++ == 0) {
			channel = FSOUND_PlaySound(FSOUND_FREE, sample);
		}
	} else {
		FSOUND_Sample_SetLoopMode(sample, FSOUND_LOOP_OFF);
		channel = FSOUND_PlaySound(FSOUND_FREE, sample);
	}
}

//-----------------------------------------------------------------------------
// Nom: Sound::setVolume(int v)
// Desc: Règle le volume. 'v' doit être négatif et représente l'atténuation
//		 en 100ième de décibels (conseil : utiliser les constantes)
//-----------------------------------------------------------------------------

void Sound::setVolume(int v)
{
}

//-----------------------------------------------------------------------------
// Nom: Sound::stop()
// Desc: Arrête le son. Il recommencera alors au début au prochain départ
//-----------------------------------------------------------------------------

void Sound::stop()
{
	if (channel != -1) {
		if (cpt_loop > 0) {
			if (--cpt_loop == 0) {
				FSOUND_StopSound(channel);
				channel = -1;
			}
		} else {
			FSOUND_StopSound(channel);
			channel = -1;
		}
	}
	unloadIfFinished();
}

//-----------------------------------------------------------------------------
// Nom: Sound::close()
// Desc: Referme le tout
//-----------------------------------------------------------------------------

void Sound::close()
{
	if (sample) {
		if (channel >= 0 && FSOUND_IsPlayingSample(channel, sample)) FSOUND_StopSound(channel);
		FSOUND_Sample_Free(sample);
	}
	sample = NULL;
	channel = -1;
	cpt_loop = 0;
}






