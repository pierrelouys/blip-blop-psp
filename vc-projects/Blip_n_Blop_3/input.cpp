/******************************************************************
*
*
*		----------------
*		  Input.cpp
*		----------------
*
*		Classe Input
*
*
*		La Classe Input représente toutes les entrées :
*
*		 - Clavier
*		 - Joystick
*
*
*
*		Prosper / LOADED -   V 0.2
*
*
*
******************************************************************/

#define BENINPUT_CPP_FILE

//-----------------------------------------------------------------------------
//		Headers
//-----------------------------------------------------------------------------

#include <cstring>

#include "graphics.h"
#include "input.h"
#include "ben_debug.h"

//-----------------------------------------------------------------------------
//		Déclaration REELLE de l'objet 'in' global
//-----------------------------------------------------------------------------

Input		in;

//-----------------------------------------------------------------------------
// Nom: Input::Input() - CONSTRUCTEUR -
// Desc: Met à NULL les valeurs susceptibles de foirer
//-----------------------------------------------------------------------------

Input::Input() : n_joy(0)
{
    memset(js, 0, sizeof(js));
	memset(buffer, 0, 256);
	memset(specialsbuffer, 0, 0xFFF);
}

Input::~Input()
{

}



//-----------------------------------------------------------------------------
// Nom: Input::open(HWND, HINSTANCE, int, int)
// Desc: Ouvre BINPUT
//-----------------------------------------------------------------------------

bool Input::open(int flags)
{
    debug << "Input::open: entered flags=" << flags << "\n";
    (void)flags;
    debug << "Input::open: before SDL_JoystickEventState\n";
    SDL_JoystickEventState(SDL_ENABLE);
    debug << "Input::open: SDL_JoystickEventState returned\n";
    debug << "Input::open: before SDL_NumJoysticks\n";
    int count = SDL_NumJoysticks();
    debug << "Input::open: SDL_NumJoysticks returned " << count
          << " error=\"" << SDL_GetError() << "\"\n";
    if (count < 0) count = 0;
    if (count > MAX_JOY) count = MAX_JOY;
    n_joy = count;

    for (int i = 0; i < MAX_JOY; ++i) {
        js[i].handle = NULL;
        memset(js[i].name, 0, sizeof(js[i].name));
        memset(js[i].buttons, 0, sizeof(js[i].buttons));
        memset(&js[i].directions, 0, sizeof(js[i].directions));
    }

    for (int i = 0; i < n_joy; ++i) {
        debug << "Input::open: before SDL_JoystickOpen index=" << i << "\n";
        js[i].handle = SDL_JoystickOpen(i);
        debug << "Input::open: SDL_JoystickOpen index=" << i << " returned "
              << (js[i].handle ? "handle" : "NULL") << " error=\""
              << SDL_GetError() << "\"\n";
        const char* name = js[i].handle ? SDL_JoystickName(js[i].handle) : NULL;
        if (!name) name = "PSP controls";
        std::strncpy(js[i].name, name, sizeof(js[i].name) - 1);
        js[i].name[sizeof(js[i].name) - 1] = '\0';
    }
    debug << "Input::open: exit n_joy=" << n_joy << "\n";
    return true;
}

//-----------------------------------------------------------------------------
// Nom: Input::update()
// Desc: Met à jour les entrées
//-----------------------------------------------------------------------------

// Nom: Input::update()
// Desc: Met à jour les entrées
//-----------------------------------------------------------------------------

void Input::update()
{
    static unsigned long updateCount = 0;
    ++updateCount;
    const bool traceUpdate = updateCount <= 10 || (updateCount % 600) == 0;
    if (traceUpdate) debug << "Input::update[" << updateCount << "]: poll events enter\n";
    unsigned int polledEvents = 0;
	SDL_Event e;
	while (SDL_PollEvent(&e)){
        ++polledEvents;
        if (polledEvents <= 5 && traceUpdate)
            debug << "Input::update: event #" << polledEvents << " type=" << e.type << "\n";

		if (e.type == SDL_QUIT)
		{
			app_killed = true;
			//exit(0);
		}	

		if (e.type == SDL_KEYDOWN)
		{
			if (e.key.keysym.sym < 255)
			{
				buffer[e.key.keysym.sym] = 1;
			}
			else
				specialsbuffer[e.key.keysym.sym & 0xFFF] = 1;
		}
		if (e.type == SDL_KEYUP)
		{
			if (e.key.keysym.sym < 255)
			{
				buffer[e.key.keysym.sym] = 0;
			}
			else
				specialsbuffer[e.key.keysym.sym & 0xFFF] = 0;
		}

		if (e.type == SDL_MOUSEBUTTONDOWN)
		{

		}

		if (e.type == SDL_JOYBUTTONDOWN || e.type == SDL_JOYBUTTONUP) {
            int slot = e.jbutton.which;
            if (slot >= 0 && slot < n_joy && e.jbutton.button < 128) {
                unsigned char down = (e.type == SDL_JOYBUTTONDOWN) ? 1 : 0;
                js[slot].buttons[e.jbutton.button] = down;
#ifdef BLIP_PSP
                if (e.jbutton.button == 2) buffer[SDLK_RETURN] = down; // Cross
                if (e.jbutton.button == 11) buffer[SDLK_ESCAPE] = down; // Start
                if (e.jbutton.button == 6) js[slot].directions.down = down;
                if (e.jbutton.button == 7) js[slot].directions.left = down;
                if (e.jbutton.button == 8) js[slot].directions.up = down;
                if (e.jbutton.button == 9) js[slot].directions.right = down;
#endif
            } else {
                debug << "Input::update: ignored button event which=" << slot << " button=" << static_cast<int>(e.jbutton.button) << " n_joy=" << n_joy << "\n";
            }
        }
		if (e.type == SDL_JOYHATMOTION && e.jhat.which >= 0 && e.jhat.which < n_joy)
		{
			js[e.jhat.which].directions.down = false;
			js[e.jhat.which].directions.right = false;
			js[e.jhat.which].directions.left = false;
			js[e.jhat.which].directions.up = false;

			if (e.jhat.hat & SDL_HAT_UP)
				js[e.jhat.which].directions.up = true;
			if (e.jhat.hat & SDL_HAT_LEFT)
				js[e.jhat.which].directions.left = true;
			if (e.jhat.hat & SDL_HAT_RIGHT)
				js[e.jhat.which].directions.right = true;
			if (e.jhat.hat & SDL_HAT_DOWN)
				js[e.jhat.which].directions.down = true;
		}

		if (e.type == SDL_JOYAXISMOTION && e.jaxis.which >= 0 && e.jaxis.which < n_joy)
		{
		
			/* Horizontal movement */

			if (e.jaxis.axis == 0)
			{
				if (e.jaxis.value < -DEAD_ZONE)
				{
					js[e.jaxis.which].directions.left = 1;
					js[e.jaxis.which].directions.right = 0;
				}

				else if (e.jaxis.value > DEAD_ZONE)
				{
					js[e.jaxis.which].directions.right = 1;
					js[e.jaxis.which].directions.left = 0;
				}

				else
				{
					js[e.jaxis.which].directions.left = 0;
					js[e.jaxis.which].directions.right = 0;
				}
			}

			/* Vertical movement */

			if (e.jaxis.axis == 1)
			{
				if (e.jaxis.value < -DEAD_ZONE)
				{
					js[e.jaxis.which].directions.up = 1;
					js[e.jaxis.which].directions.down = 0;
				}

				else if (e.jaxis.value > DEAD_ZONE)
				{
					js[e.jaxis.which].directions.down = 1;
					js[e.jaxis.which].directions.up = 0;
				}

				else
				{
					js[e.jaxis.which].directions.up = 0;
					js[e.jaxis.which].directions.down = 0;
				}
			}
		}

	}
    if (traceUpdate) debug << "Input::update[" << updateCount << "]: poll events exit count=" << polledEvents << "\n";
	/*if (dikeyb != NULL)
		dikeyb->GetDeviceState(sizeof(buffer), (void *)&buffer);

	for (int i = 0; i < n_joy; i++) {
		if (dijoy[i] != NULL) {
			dijoy[i]->Poll();
			dijoy[i]->GetDeviceState(sizeof(DIJOYSTATE), (void*) &js[i]);
		}
	}*/
}

//-----------------------------------------------------------------------------
// Nom: Input::waitKey()
// Desc: Attends que l'utilisateur tape une touche et renvoie sa valeur
//-----------------------------------------------------------------------------

unsigned int Input::waitKey()
{
    debug << "Input::waitKey: entered; waiting for a control\n";
	unsigned int	key = 0;
    unsigned long waitLoops = 0;
	while (1)
	{
        ++waitLoops;
        if (waitLoops <= 3 || (waitLoops % 600) == 0)
            debug << "Input::waitKey: loop=" << waitLoops << "\n";
		update();
		for (int i = 0; i < 255; i++)
		{
			if (buffer[i] != 0)
			{
				return i;
			}
		}
		for (int i = 0; i < 0xFFF; i++)
		{
			if (specialsbuffer[i] != 0)
			{
				return i | 0x40000000;
			}
		}

		for (int i = 0; i < 128; i++)
		{
			for (int k = 0; k < n_joy; k++)
			{
				if (js[k].buttons[i] == 1)
				{
					int k2 = (k + 1) * (1 << 10) + i;
					return k2;
				}
					//return (js[k].buttons[i] | (0x400));
			}
		}

		for (int k = 0; k < n_joy; k++)
		{
			if (js[k].directions.down)
			{
				int k2 = (k + 1) * (1 << 10) + JOY_DOWN;
				return k2;
			}
			if (js[k].directions.left)
			{
				int k2 = (k + 1) * (1 << 10) + JOY_LEFT;
				return k2;
			}
			if (js[k].directions.right)
			{
				int k2 = (k + 1) * (1 << 10) + JOY_RIGHT;
				return k2;
			}
			if (js[k].directions.up)
			{
				int k2 = (k + 1) * (1 << 10) + JOY_UP;
				return k2;
			}
			//return (js[k].buttons[i] | (0x400));
		}
	}
	/*unsigned int	i = 0;
	int				j;
	int				k;

	while (key == 0) {
		update();

		for (i = 0; i < 256; i++)
			if (scanKey(i))
				key = i;

		for (i = 0; i < (unsigned int)n_joy; i++) {
			k = (i + 1) * (1 << 10);

			for (j = 0; j < 14; j++)
				if (scanKey(k + j))
					key = k + j;
		}
	}*/

	return key;
}

//-----------------------------------------------------------------------------
// Nom: Input::waitClean()
// Desc: Attends qu'aucune touche ne soit enfoncée
//-----------------------------------------------------------------------------

void Input::waitClean()
{
    debug << "Input::waitClean: entered\n";
    unsigned long cleanLoops = 0;
	while (1)
	{
        ++cleanLoops;
        if (cleanLoops <= 3 || (cleanLoops % 600) == 0)
            debug << "Input::waitClean: loop=" << cleanLoops << "\n";
		bool j = false;
		update();
		for (int i = 0; i < 255; i++)
		{
			if (buffer[i] != 0)
			{
				j = true;
			}
		}
		for (int i = 0; i < 0xFFF; i++)
		{
			if (specialsbuffer[i] != 0)
			{
				j = true;
			}
		}

		for (int i = 0; i < 128; i++)
		{
			for (int k = 0; k < n_joy; k++)
			{
				if (js[k].buttons[i] == 1)
				{
					j = true;
				}
			}
		}

		for (int k = 0; k < n_joy; k++)
		{
			if (js[k].directions.down || js[k].directions.up || js[k].directions.left || js[k].directions.right)
			j = true;
		}

		if (!j) {
            debug << "Input::waitClean: done after loops=" << cleanLoops << "\n";
			return;
        }
	}
	/*unsigned int		i, j = 1;		// Bcoz si j = 0 alors on sort tout de suite!

	while (j) {
		update();
		j = 0;
		for (i = 0; i < 256; i++)
			j |= scanKey(i);

		for (i = 0; i < (unsigned int)n_joy; i++) {
			unsigned int k = (i + 1) * (1 << 10);

			for (int l = 0; l < 14; l++)
				j |= scanKey(k + l);
		}
	}*/

}

//-----------------------------------------------------------------------------
// Nom: Input::setAlias()
// Desc: Règle la valeur d'un alias
//-----------------------------------------------------------------------------
void Input::setAlias(int a, unsigned int val)
{
	aliastab[a] = val;
}

//-----------------------------------------------------------------------------
// Nom: Input::close()
// Desc: Ferme toutes les entrées
//-----------------------------------------------------------------------------

void Input::close()
{
    debug << "Input::close: enter n_joy=" << n_joy << "\n";
    for (int i = 0; i < MAX_JOY; ++i) {
        if (js[i].handle) SDL_JoystickClose(js[i].handle);
        js[i].handle = NULL;
    }
    n_joy = 0;
	/*if (dikeyb != NULL) {
		dikeyb->Unacquire();
		dikeyb->Release();
		dikeyb = NULL;
	}

	if (dinput != NULL) {
		dinput->Release();
		dinput = NULL;
	}

	for (int i = 0; i < n_joy; i++) {
		if (dijoy[i] != NULL) {
			dijoy[i]->Release();
			dijoy[i] = NULL;
		}
	}

	n_joy = 0;*/
}


//-----------------------------------------------------------------------------

bool Input::anyKeyPressed()
{
	unsigned int	i;
	unsigned int	k;
	int key = 0;

	update();
	for (int i = 0; i < 255; i++)
	{
		if (buffer[i] != 0)
		{
			return true;
		}
	}
	for (int i = 0; i < 0xFFF; i++)
	{
		if (specialsbuffer[i] != 0)
		{
			return true;
		}
	}

	for (int i = 0; i < 128; i++)
	{
		for (int k = 0; k < n_joy; k++)
		{
			if (js[k].buttons[i] == 1)
			{
				return true;
			}
		}
	}

	for (int k = 0; k < n_joy; k++)
	{
		if (js[k].directions.down || js[k].directions.up || js[k].directions.left || js[k].directions.right)
			return true;
	}

	return false;


	/*int j;

	update();

	for (i = 0; i < 256; i++)
		if (scanKey(i))
			key = i;

	for (i = 0; i < (unsigned int)n_joy; i++) {
		k = (i + 1) * (1 << 10);

		for (j = 0; j < 14; j++)
			if (scanKey(k + j))
				key = k + j;
	}*/
}

int Input::scanKey(unsigned int k) const
{
	/*int j = (k >> 10);

	if (j == 0)
		return buffer[k] & 0x80;

	j -= 1;

	if (j < 0 || j >= n_joy)
		return 0;
	else {
		int		z = 0;
		int		k2 = k & 0x3FF;

		switch (k2) {
			case JOY_UP:
				if (js[j].lY < -200) z = 1;
				break;

			case JOY_DOWN:
				if (js[j].lY > 200) z = 1;
				break;

			case JOY_LEFT:
				if (js[j].lX < -200) z = 1;
				break;

			case JOY_RIGHT:
				if (js[j].lX > 200) z = 1;
				break;

			default:
				z = (js[j].rgbButtons[k2] & 0x80);
				break;
		}

		return z;
	}*/
	if (((k >> 10) & 0xFFu) > 0)
	{
		/*
		REMEMBER
		That the joystick number starts from 1, but the array starts from 0
		*/
		int j = (k >> 10) & 0xFF;
		int b = k & 0xFF;
        if (j < 1 || j > n_joy || b >= 128) return 0;

		if (b == JOY_UP)
			return js[j - 1].directions.up;
		if (b == JOY_DOWN)
			return js[j - 1].directions.down;
		if (b == JOY_RIGHT)
			return js[j - 1].directions.right;
		if (b == JOY_LEFT)
			return js[j - 1].directions.left;

		int r = js[j-1].buttons[b];
		return r;
	}
	else if (k<255)
		return buffer[k];
	else 
		return specialsbuffer[k & 0xFFF];

	return 0;
}

//-----------------------------------------------------------------------------
// Nom: Input::waitKey()
// Desc: Attends que l'utilisateur tape une touche et renvoie sa valeur
//-----------------------------------------------------------------------------

bool Input::reAcquire()
{
	/*if (dinput == NULL)
		return false;

	if (dikeyb != NULL)
		dikeyb->Acquire();

	for (int i = 0; i < MAX_JOY; i++)
		if (dijoy[i] != NULL)
			dijoy[i]->Acquire();*/

	return true;
}
