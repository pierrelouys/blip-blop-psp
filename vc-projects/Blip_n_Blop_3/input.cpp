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

#ifdef BLIP_PSP
#include <pspctrl.h>
#endif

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
	memset(buffer, 0, sizeof(buffer));
	memset(specialsbuffer, 0, sizeof(specialsbuffer));
	memset(js, 0, sizeof(js));
}

Input::~Input()
{
    close();
}



//-----------------------------------------------------------------------------
// Nom: Input::open(HWND, HINSTANCE, int, int)
// Desc: Ouvre BINPUT
//-----------------------------------------------------------------------------
// PSP-safe SDL2 input setup and event translation.
//-----------------------------------------------------------------------------

bool Input::open(int flags)
{
    (void)flags;
#ifdef BLIP_PSP
    // Avoid SDL_JOYSTICK on PSP: it was the last SDL subsystem before the
    // file-open stall observed during startup. Read the physical PSP pad
    // directly and expose it through the legacy joystick aliases instead.
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    n_joy = 1;
    for (int i = 0; i < MAX_JOY; ++i) {
        js[i].handle = NULL;
        memset(js[i].name, 0, sizeof(js[i].name));
        memset(js[i].buttons, 0, sizeof(js[i].buttons));
        memset(&js[i].directions, 0, sizeof(js[i].directions));
    }
    std::strncpy(js[0].name, "PSP controls", sizeof(js[0].name) - 1);
    return true;
#else
    SDL_JoystickEventState(SDL_ENABLE);

    int count = SDL_NumJoysticks();
    if (count < 0)
        count = 0;
    if (count > MAX_JOY)
        count = MAX_JOY;
    n_joy = count;

    for (int i = 0; i < MAX_JOY; ++i) {
        if (js[i].handle) {
            SDL_JoystickClose(js[i].handle);
            js[i].handle = NULL;
        }
        memset(js[i].name, 0, sizeof(js[i].name));
        memset(js[i].buttons, 0, sizeof(js[i].buttons));
        memset(&js[i].directions, 0, sizeof(js[i].directions));
    }

    for (int i = 0; i < n_joy; ++i) {
        js[i].handle = SDL_JoystickOpen(i);
        const char* name = js[i].handle ? SDL_JoystickName(js[i].handle) : NULL;
        if (!name || !*name)
            name = "Joystick";
        std::strncpy(js[i].name, name, sizeof(js[i].name) - 1);
        js[i].name[sizeof(js[i].name) - 1] = '\0';
    }
    return true;
#endif
}

//-----------------------------------------------------------------------------
// Nom: Input::update()
// Desc: Polls SDL2 keyboard/joystick events and updates legacy aliases.
//-----------------------------------------------------------------------------

void Input::update()
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) {
            app_killed = true;
        }

        if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
            const int down = (e.type == SDL_KEYDOWN) ? 1 : 0;
            const SDL_Keycode key = e.key.keysym.sym;
            if (key >= 0 && key < 255) {
                buffer[key] = static_cast<char>(down);
            } else if (key >= 0 && (static_cast<unsigned int>(key) & 0xFFFu) < sizeof(specialsbuffer)) {
                specialsbuffer[static_cast<unsigned int>(key) & 0xFFFu] = static_cast<char>(down);
            }
        }

        SDL_JoystickID eventWhich = -1;
        if (e.type == SDL_JOYBUTTONDOWN || e.type == SDL_JOYBUTTONUP)
            eventWhich = e.jbutton.which;
        else if (e.type == SDL_JOYHATMOTION)
            eventWhich = e.jhat.which;
        else if (e.type == SDL_JOYAXISMOTION)
            eventWhich = e.jaxis.which;

        int slot = -1;
        if (eventWhich >= 0) {
            for (int i = 0; i < n_joy; ++i) {
                if (js[i].handle && SDL_JoystickInstanceID(js[i].handle) == eventWhich) {
                    slot = i;
                    break;
                }
            }
            // A few older SDL PSP backends use the device index as `which`.
            if (slot < 0 && eventWhich < n_joy)
                slot = static_cast<int>(eventWhich);
        }

        if ((e.type == SDL_JOYBUTTONDOWN || e.type == SDL_JOYBUTTONUP) &&
            slot >= 0 && slot < n_joy) {
            const int down = (e.type == SDL_JOYBUTTONDOWN) ? 1 : 0;
            const int button = e.jbutton.button;
            if (button >= 0 && button < static_cast<int>(sizeof(js[slot].buttons)))
                js[slot].buttons[button] = static_cast<unsigned char>(down);

#ifdef BLIP_PSP
            // PSPDEV SDL joystick layout: Triangle=0, Circle=1, Cross=2,
            // Square=3, Down=6, Left=7, Up=8, Right=9, Start=11.
            if (button == 2) buffer[SDLK_RETURN] = static_cast<char>(down); // Cross
            if (button == 11) buffer[SDLK_ESCAPE] = static_cast<char>(down); // Start
            if (button == 6) js[slot].directions.down = down != 0;
            if (button == 7) js[slot].directions.left = down != 0;
            if (button == 8) js[slot].directions.up = down != 0;
            if (button == 9) js[slot].directions.right = down != 0;
#endif
        }

        if (e.type == SDL_JOYHATMOTION && slot >= 0 && slot < n_joy) {
            js[slot].directions.down = (e.jhat.value & SDL_HAT_DOWN) != 0;
            js[slot].directions.right = (e.jhat.value & SDL_HAT_RIGHT) != 0;
            js[slot].directions.left = (e.jhat.value & SDL_HAT_LEFT) != 0;
            js[slot].directions.up = (e.jhat.value & SDL_HAT_UP) != 0;
        }

        if (e.type == SDL_JOYAXISMOTION && slot >= 0 && slot < n_joy) {
            if (e.jaxis.axis == 0) {
                js[slot].directions.left = e.jaxis.value < -DEAD_ZONE;
                js[slot].directions.right = e.jaxis.value > DEAD_ZONE;
            } else if (e.jaxis.axis == 1) {
                js[slot].directions.up = e.jaxis.value < -DEAD_ZONE;
                js[slot].directions.down = e.jaxis.value > DEAD_ZONE;
            }
        }
    }
#ifdef BLIP_PSP
    // Native PSP input keeps game controls working without SDL's joystick
    // subsystem. SDL's PSP video/event backend remains responsible for video
    // events; physical buttons are sampled here on the game thread.
    SceCtrlData pad;
    std::memset(&pad, 0, sizeof(pad));
    if (sceCtrlReadBufferPositive(&pad, 1) > 0 && n_joy > 0) {
        DIJOYSTATE& joy = js[0];
        std::memset(joy.buttons, 0, sizeof(joy.buttons));
        joy.buttons[0] = (pad.Buttons & PSP_CTRL_TRIANGLE) != 0;
        joy.buttons[1] = (pad.Buttons & PSP_CTRL_CIRCLE) != 0;
        joy.buttons[2] = (pad.Buttons & PSP_CTRL_CROSS) != 0;
        joy.buttons[3] = (pad.Buttons & PSP_CTRL_SQUARE) != 0;
        joy.buttons[4] = (pad.Buttons & PSP_CTRL_LTRIGGER) != 0;
        joy.buttons[5] = (pad.Buttons & PSP_CTRL_RTRIGGER) != 0;
        joy.buttons[6] = (pad.Buttons & PSP_CTRL_DOWN) != 0;
        joy.buttons[7] = (pad.Buttons & PSP_CTRL_LEFT) != 0;
        joy.buttons[8] = (pad.Buttons & PSP_CTRL_UP) != 0;
        joy.buttons[9] = (pad.Buttons & PSP_CTRL_RIGHT) != 0;
        joy.buttons[10] = (pad.Buttons & PSP_CTRL_SELECT) != 0;
        joy.buttons[11] = (pad.Buttons & PSP_CTRL_START) != 0;
        joy.buttons[12] = (pad.Buttons & PSP_CTRL_HOME) != 0;
        joy.directions.left = ((pad.Buttons & PSP_CTRL_LEFT) != 0) || pad.Lx < 96;
        joy.directions.right = ((pad.Buttons & PSP_CTRL_RIGHT) != 0) || pad.Lx > 160;
        joy.directions.up = ((pad.Buttons & PSP_CTRL_UP) != 0) || pad.Ly < 96;
        joy.directions.down = ((pad.Buttons & PSP_CTRL_DOWN) != 0) || pad.Ly > 160;
        buffer[SDLK_RETURN] = joy.buttons[2] ? 1 : 0; // Cross = confirm
        buffer[SDLK_ESCAPE] = joy.buttons[11] ? 1 : 0; // Start = menu/back
    }
#endif
}

//-----------------------------------------------------------------------------
// Nom: Input::waitKey()
// Desc: Attends que l'utilisateur tape une touche et renvoie sa valeur
//-----------------------------------------------------------------------------

unsigned int Input::waitKey()
{
	unsigned int	key = 0;

	while (1)
	{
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
	//Waits for all keys to be released?
	while (1)
	{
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

		if (!j)
			return;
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
    for (int i = 0; i < MAX_JOY; ++i) {
        if (js[i].handle) {
            SDL_JoystickClose(js[i].handle);
            js[i].handle = NULL;
        }
        memset(js[i].buttons, 0, sizeof(js[i].buttons));
        memset(&js[i].directions, 0, sizeof(js[i].directions));
    }
    n_joy = 0;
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
		int j = static_cast<int>((k >> 10) & 0xFFu);
		int b = static_cast<int>(k & 0xFFu);
        if (j < 1 || j > n_joy || b < 0 || b >= 128)
            return 0;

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
