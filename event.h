/******************************************************************
*
*
*		------------
*		  Event.h
*		------------
*
*		Classe Evenement
*
*		La classe mère de tous les évenements
*
*
*		Prosper / LOADED -   2 Aout 2000
*
*
*
******************************************************************/

#ifndef _Event_
#define _Event_

#include "globals.h"

class Event
{
public:
	int		x_activation;

	inline virtual bool aReveiller()
	{
		// Level event activation coordinates were authored for a 640-logical-
		// pixel viewport. The PSP stage view exposes extra world space on the
		// right, so wake events when that additional strip enters the viewport
		// rather than waiting until the camera's left edge reaches them. This
		// also lets end-of-stage flags and the stork transition run before the
		// wider camera reaches its earlier right-edge stop. Desktop stays as-is.
		const int widerViewLead = GAME_VIEW_WIDTH - 640;
		return (x_activation <= offset + widerViewLead);
	};

	inline virtual bool aActiver()
	{
		return true;
	};

	virtual void doEvent() = 0;
};

#endif
