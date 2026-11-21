/******************************************************************
*
*
*		-----------------
*		   RPGPlayer.h
*		-----------------
*
*
*
*		Prosper / LOADED -   V 0.1 - 17 Juillet 2000
*
*
*
******************************************************************/

#include <fstream>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <utility>
#include "lgx_packer.h"
#include "rpg_player.h"
#include "bb_diag.h"
#include "globals.h"
#include "txt_data.h"
#include "couille.h"
#include "scroll.h"


RPGPlayer::RPGPlayer() : focus(0), key_released(false), skiped(false)
{
	pic_tab[0] = NULL;
	pic_tab[1] = NULL;

	nimage[0] = 0;
	nimage[1] = 0;

	ntxt[0] = 0;
	ntxt[1] = 0;
}


void RPGPlayer::attachFile(const char * f)
{
    fic_name_ = f;
}


bool RPGPlayer::startPlay(int n)
{
	fic_.open(fic_name_.c_str());

	if (fic_.is_open() == 0) {
                BB_AssetEvent("FAIL", "rpg-script", fic_name_.c_str(), -1,
                              BB_AssetFileSize(fic_name_.c_str()), "could not open RPG script");
		debug << "RPGPlayer::startPlay() -> Cannot open " << fic_name_ << "\n";
		return false;
	}
        BB_AssetEvent("LOAD", "rpg-script", fic_name_.c_str(), 0,
                      BB_AssetFileSize(fic_name_.c_str()),
                      "text streamed through ifstream; persistent parsed-string memory not measured here");

        buffer1_ = "rpg=" + std::to_string(n);
        std::getline(fic_, buffer2_);

	while (!fic_.eof() && buffer1_ != buffer2_)
		std::getline(fic_, buffer2_);

	if (fic_.eof()) {
		debug << "RPGPlayer::startPlay() -> Ne trouve pas la scene " << n << "\n";
		return false;
	}

	nimage[0]		= -1;
	nimage[1]		= -1;
	ntxt[0]			= -1;
	ntxt[1]			= -1;

	nbjoueurs		= list_joueurs.size();
	key_released	= false;
	skiped			= false;
	focus			= 0;
	cur_joueur		= 0;
        wait_.Reset(0);

	Couille *	c;
	int			i = 0;

        for (Couille* c : list_joueurs) {
		if (c->id_couille == ID_BLIP)
			base_joueur[i] = 0;
		else
			base_joueur[i] = 6;

		i += 1;
	}

	return true;
}


void RPGPlayer::stopPlay()
{
	fic_.close();
        if (!fic_name_.empty())
            BB_AssetEvent("UNLOAD", "rpg-script", fic_name_.c_str(), 0,
                          BB_AssetFileSize(fic_name_.c_str()), "RPG file stream closed");
}

bool RPGPlayer::drawScene(SDL::Surface * surf)
{
	bool	not_finished = true;

	in.update();

	if (in.anyKeyPressed()) {
		if (in.scanKey(DIK_ESCAPE)) {
			in.waitClean();

			while (updateScene());

			return false;
		}

		if (key_released && (time_.elapsed() >= 750)) {
			wait_.Reset(0);
			key_released = false;
		}
	} else {
		key_released = true;
	}


	if (wait_.is_zero()) {
		not_finished = updateScene();
        }

	// Prepare wrapped layouts first. The same cached layouts are used below to
	// draw the glyphs, so this step does not allocate or re-wrap text per frame.
	const bool hasTopText = ntxt[0] >= 0 &&
	        static_cast<std::size_t>(ntxt[0]) < txt_data.size() && !txt_data[ntxt[0]].empty();
	const bool hasBottomText = ntxt[1] >= 0 &&
	        static_cast<std::size_t>(ntxt[1]) < txt_data.size() && !txt_data[ntxt[1]].empty();
	// When both dialogue slots are active, keep their regions separate. If only
	// one slot has text, allow it to use the otherwise empty vertical space.
	const int topTextX = 120, topTextY = 128, topTextRight = 640;
	const int topTextLimit = hasBottomText ? 292 : 458;
	const int bottomTextX = 20, bottomTextY = 308, bottomTextRight = 535;
	const int bottomTextLimit = 458;
	const int preferredLineWidth = 480; // 60% wider than the previous 300px column.
	int topTextHeight = 0;
	int bottomTextHeight = 0;
	if (hasTopText)
		topTextHeight = fnt_rpg.measureMWBounded(surf, topTextX, topTextY,
		        txt_data[ntxt[0]].c_str(), topTextRight, topTextLimit, preferredLineWidth);
	if (hasBottomText)
		bottomTextHeight = fnt_rpg.measureMWBounded(surf, bottomTextX, bottomTextY,
		        txt_data[ntxt[1]].c_str(), bottomTextRight, bottomTextLimit, preferredLineWidth);

	// Shade only the actual text extent plus small padding. Large fixed-height
	// bands were both visually wrong and the source of the dialogue framerate hit.
	Rect r;
	if (nimage[0] >= 0 && hasTopText && topTextHeight > 0) {
		r.left = 100;
		r.top = topTextY - 4;
		r.right = topTextRight;
		r.bottom = std::min(hasBottomText ? 296 : 466, topTextY + topTextHeight + 4);
		LGXpaker.halfTone(surf, &r);
	}
	if (nimage[1] >= 0 && hasBottomText && bottomTextHeight > 0) {
		r.left = 0;
		r.top = bottomTextY - 4;
		r.right = 540;
		r.bottom = std::min(466, bottomTextY + bottomTextHeight + 4);
		LGXpaker.halfTone(surf, &r);
	}

	// Affiche les têtes de con
	//
	if (pic_tab[0] != NULL && nimage[0] >= 0 && nimage[0] < (*pic_tab[0]).getSize())
		(*pic_tab[0])[nimage[0]]->PasteTo(surf, 0, 120);

	if (vbuffer_wide > 640) {
		if (pic_tab[1] != NULL && nimage[1] >= 0 && nimage[1] < (*pic_tab[1]).getSize())
			(*pic_tab[1])[nimage[1]]->PasteTo(surf, 540, 300);
	} else {
		if (pic_tab[1] != NULL && nimage[1] >= 0 && nimage[1] < (*pic_tab[1]).getSize())
			(*pic_tab[1])[nimage[1]]->PasteTo(surf, 538, 300);
	}

	// Render every RPG text through the same cached layout, including explicit
	// newlines and unusually long words. Overflow is reported by text ID rather
	// than being silently clipped after a guessed, fixed-height panel.
	static std::set<std::pair<int, int> > warnedDialogueLayouts;
	if (hasTopText && !fnt_rpg.printMWBounded(surf, topTextX, topTextY,
	        txt_data[ntxt[0]].c_str(), topTextRight, topTextLimit, preferredLineWidth)) {
		if (warnedDialogueLayouts.insert(std::make_pair(0, ntxt[0])).second)
			BB_DiagPrintf("[BB-DIAG] dialogue layout: top text id=%d (%lu bytes) exceeds the available region\n",
			              ntxt[0], static_cast<unsigned long>(txt_data[ntxt[0]].size()));
	}
	if (hasBottomText && !fnt_rpg.printMWBounded(surf, bottomTextX, bottomTextY,
	        txt_data[ntxt[1]].c_str(), bottomTextRight, bottomTextLimit, preferredLineWidth)) {
		if (warnedDialogueLayouts.insert(std::make_pair(1, ntxt[1])).second)
			BB_DiagPrintf("[BB-DIAG] dialogue layout: bottom text id=%d (%lu bytes) exceeds the available region\n",
			              ntxt[1], static_cast<unsigned long>(txt_data[ntxt[1]].size()));
	}

	return not_finished;
}

bool RPGPlayer::updateScene()
{
	bool	ready_to_draw = false;

	while (!ready_to_draw && read() && buffer1_ != "stop") {

		// D'abord, on analyse les cas ou on n'a pas besoin de couper
		//
		if (buffer1_ == "endif") {
//			debug<<"endif\n";
		} else if (buffer1_ == "bbswap") {
			cur_joueur += 1;
			cur_joueur %= nbjoueurs;
		} else {
			// Coupe le schnuff en 2 buffer1:txt1 et buffer2:txt2
			// tel que dans le fichier il y a "txt1=txt2"
			//
			int pos = buffer1_.find('=');
			buffer2_ = buffer1_.substr(pos + 1);
                        buffer1_ = buffer1_.substr(0, pos);

			if (buffer1_ == "ifnbj") {
				if (nbjoueurs != std::stoi(buffer2_)) {
					// Si la condition est fausse on skipe le tout
					while (read() && buffer1_ != "endif");
				}
			} else if (buffer1_ == "focus") {
				// Gère le focus

				if (buffer2_ == "haut")
					focus = 0;
				else if (buffer2_ == "bas")
					focus = 1;
				else
					error(buffer2_);
			} else if (buffer1_ == "id") {
				// Gère l'identité de la PBK de la case

				if (buffer2_ == "joueur") {
					pic_tab[focus] = &pbk_rpg_bb;
					id[focus] = ID_JOUEUR;
				} else if (buffer2_ == "ennemi") {
					pic_tab[focus] = &pbk_rpg;
					id[focus] = ID_ENNEMI;
				} else
					error(buffer2_);
			} else if (buffer1_ == "img") {
				// Change l'image

				if (id[focus] == ID_JOUEUR)
					nimage[focus] = std::stoi(buffer2_) + base_joueur[cur_joueur];
				else
					nimage[focus] = std::stoi(buffer2_);
			} else if (buffer1_ == "txt") {
				// Change le texte

				ntxt[focus] = std::stoi(buffer2_);
			} else if (buffer1_ == "affiche") {
				// Près pour l'affichage

				time_.Reset();
				wait_.Reset(std::stoi(buffer2_));
				ready_to_draw = true;
			} else if (buffer1_ == "flag") {
				// Flag

				int pos = buffer2_.find('.');
				int val = std::stoi(buffer2_.substr(pos + 1));
                                buffer2_ = buffer2_.substr(0, pos);

				game_flag[std::stoi(buffer2_)] = val;
//				debug<<"Flag "<<atoi(buffer2)<<"="<<val<<"\n";
			} else {
				error(buffer1_);
			}
		}
	}

	return ready_to_draw;
}


bool RPGPlayer::read()
{
        std::getline(fic_, buffer1_);

	// Skip les commentaires
	//
	while (!fic_.eof() && buffer1_[0] == ';')
		std::getline(fic_, buffer1_);

        return !fic_.eof();
}



void RPGPlayer::error(const std::string& err_msg)
{
	debug << "RPGPlayer::updateScene() -> Erreur de syntaxe :'" << err_msg << "'\n";
}









