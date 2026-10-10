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
#if defined(__PSP__)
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
    memset(aliastab, 0, sizeof(aliastab));
    memset(js, 0, sizeof(js));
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

    (void)flags;
    SDL_JoystickEventState(SDL_TRUE);

    this->n_joy = SDL_NumJoysticks();
    if (this->n_joy < 0) this->n_joy = 0;
    if (this->n_joy > MAX_JOY) this->n_joy = MAX_JOY;

    for (int i = 0; i < n_joy; i++) {
        js[i].handle = SDL_JoystickOpen(i);
        const char* joyName = js[i].handle ? SDL_JoystickName(js[i].handle) : nullptr;
        strncpy(js[i].name, joyName ? joyName : "Controller", sizeof(js[i].name) - 1);
        js[i].name[sizeof(js[i].name) - 1] = '\0';
        memset(js[i].buttons, 0, sizeof(js[i].buttons));
        memset(&js[i].directions, 0, sizeof(js[i].directions));
    }
#if defined(__PSP__)
    // Use analog mode so both the D-pad and nub are available to the game.
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
#endif

	/*if (dinput != NULL) {
		debug << "Input::open->DINPUT déjà initialisé!\n";
		return false;
	}

	if (DirectInput8Create(inst, DIRECTINPUT_VERSION, IID_IDirectInput8, (void**)&dinput, NULL) != DI_OK) {
		debug << "Input::open->Ne peut pas ouvrir DINPUT\n";
		dinput = NULL;
		return false;
	}


	if (flags & BINPUT_KEYB) {
		if (dinput->CreateDevice(GUID_SysKeyboard, (LPDIRECTINPUTDEVICE8A *)&dikeyb, NULL) != DI_OK) {
			debug << "Input::open->Ne peut pas créer le clavier!\n";
			dikeyb = NULL;
			return false;
		} else {
			if (dikeyb->SetDataFormat(&c_dfDIKeyboard) != DI_OK) {
				debug << "Input::open->Ne peut pas initialiser le clavier (set data)\n";
				dikeyb->Release();
				dikeyb = NULL;
				return false;
			} else {
				if (dikeyb->SetCooperativeLevel(wh, cl) != DI_OK) {
					debug << "Input::open->Ne peut pas règler le coop du clavier\n";
					dikeyb->Release();
					dikeyb = NULL;
					return false;
				} else
					dikeyb->Acquire();
			}
		}
	}

	// Associe le joystick
	//
	if (flags & BINPUT_JOY) {
		if (dinput->EnumDevices(DI8DEVTYPE_GAMEPAD, EnumJoysticksCallback, this, DIEDFL_ATTACHEDONLY) != DI_OK) {
			debug << "Cannot enumerate joysticks\n";
		} else {
			debug << n_joy << " joystick(s) found\n";

			for (int i = 0; i < n_joy; i++) {
				if (dijoy[i] != NULL) {
					if (dijoy[i]->SetDataFormat(&c_dfDIJoystick) != DI_OK) {
						debug << "Cannot initialise joystick " << i << "\n";
						dijoy[i]->Release();
						dijoy[i] = NULL;
					} else {
						if (dijoy[i]->SetCooperativeLevel(wh, DISCL_EXCLUSIVE | DISCL_FOREGROUND) != DI_OK) {
							debug << "Cannot set priority level of joystick " << i << "\n";
							dijoy[i]->Release();
							dijoy[i] = NULL;
						} else {
							DIPROPRANGE diprg;

							diprg.diph.dwSize       = sizeof(diprg);
							diprg.diph.dwHeaderSize = sizeof(diprg.diph);
							diprg.diph.dwObj        = DIJOFS_X;
							diprg.diph.dwHow        = DIPH_BYOFFSET;
							diprg.lMin              = -1000;
							diprg.lMax              = +1000;

							dijoy[i]->SetProperty(DIPROP_RANGE, &diprg.diph);

							diprg.diph.dwObj        = DIJOFS_Y;
							dijoy[i]->SetProperty(DIPROP_RANGE, &diprg.diph);

							DIPROPDWORD dipdw;

							dipdw.diph.dwSize       = sizeof(DIPROPDWORD);
							dipdw.diph.dwHeaderSize = sizeof(dipdw.diph);
							dipdw.diph.dwHow        = DIPH_BYOFFSET;
							dipdw.dwData            = 5000;

							dipdw.diph.dwObj         = DIJOFS_X;
							dijoy[i]->SetProperty(DIPROP_DEADZONE, &dipdw.diph);

							dipdw.diph.dwObj = DIJOFS_Y;
							dijoy[i]->SetProperty(DIPROP_DEADZONE, &dipdw.diph);


							if (dijoy[i]->Acquire() != DI_OK) {
								debug << "Cannot get joystick " << i << "\n";
							}
						}
					}
				}
			}
		}
	}*/

	return true;
}

//-----------------------------------------------------------------------------
// Nom: Input::update()
// Desc: Met à jour les entrées
//-----------------------------------------------------------------------------

void Input::update()
{
	SDL_Event e;
	while (SDL_PollEvent(&e)){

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
            if (e.jbutton.which >= 0 && e.jbutton.which < n_joy &&
                e.jbutton.button < sizeof(js[0].buttons)) {
                js[e.jbutton.which].buttons[e.jbutton.button] =
                    (e.type == SDL_JOYBUTTONDOWN) ? 1 : 0;
            }
        }
        if (e.type == SDL_JOYHATMOTION && e.jhat.which >= 0 && e.jhat.which < n_joy) {
            js[e.jhat.which].directions.down = (e.jhat.hat & SDL_HAT_DOWN) != 0;
            js[e.jhat.which].directions.right = (e.jhat.hat & SDL_HAT_RIGHT) != 0;
            js[e.jhat.which].directions.left = (e.jhat.hat & SDL_HAT_LEFT) != 0;
            js[e.jhat.which].directions.up = (e.jhat.hat & SDL_HAT_UP) != 0;
        }

        if (e.type == SDL_JOYAXISMOTION && e.jaxis.which >= 0 && e.jaxis.which < n_joy) {
            if (e.jaxis.axis == 0) {
                js[e.jaxis.which].directions.left = e.jaxis.value < -DEAD_ZONE;
                js[e.jaxis.which].directions.right = e.jaxis.value > DEAD_ZONE;
            } else if (e.jaxis.axis == 1) {
                js[e.jaxis.which].directions.up = e.jaxis.value < -DEAD_ZONE;
                js[e.jaxis.which].directions.down = e.jaxis.value > DEAD_ZONE;
            }
        }
    }

#if defined(__PSP__)
    // The legacy control bindings are keyboard-key based. Mirror PSP pad state
    // onto those SDL key slots so existing configs/menus continue to work.
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    pad.Lx = 128;
    pad.Ly = 128;
    sceCtrlPeekBufferPositive(&pad, 1);
    const bool up = (pad.Buttons & PSP_CTRL_UP) != 0 || pad.Ly < 88;
    const bool down = (pad.Buttons & PSP_CTRL_DOWN) != 0 || pad.Ly > 168;
    const bool left = (pad.Buttons & PSP_CTRL_LEFT) != 0 || pad.Lx < 88;
    const bool right = (pad.Buttons & PSP_CTRL_RIGHT) != 0 || pad.Lx > 168;
    const bool cross = (pad.Buttons & PSP_CTRL_CROSS) != 0;
    const bool circle = (pad.Buttons & PSP_CTRL_CIRCLE) != 0;
    const bool square = (pad.Buttons & PSP_CTRL_SQUARE) != 0;
    const bool triangle = (pad.Buttons & PSP_CTRL_TRIANGLE) != 0;
    const bool lTrigger = (pad.Buttons & PSP_CTRL_LTRIGGER) != 0;
    const bool rTrigger = (pad.Buttons & PSP_CTRL_RTRIGGER) != 0;
    const bool start = (pad.Buttons & PSP_CTRL_START) != 0;
    const bool select = (pad.Buttons & PSP_CTRL_SELECT) != 0;
    const auto setKeyState = [this](unsigned int key, bool pressed) {
        if (key < sizeof(buffer)) {
            buffer[key] = pressed ? 1 : 0;
        } else {
            specialsbuffer[key & 0xFFF] = pressed ? 1 : 0;
        }
    };
    setKeyState(SDLK_UP, up);
    setKeyState(SDLK_DOWN, down);
    setKeyState(SDLK_LEFT, left);
    setKeyState(SDLK_RIGHT, right);
    setKeyState(SDLK_RETURN, cross);
    setKeyState(SDLK_LCTRL, cross);  // default fire binding
    setKeyState(SDLK_MENU, circle);   // default jump binding
    setKeyState(SDLK_SPACE, triangle || square); // default super binding
    setKeyState(SDLK_LSHIFT, lTrigger);
    setKeyState(SDLK_RSHIFT, rTrigger);
    setKeyState(SDLK_ESCAPE, start);
    setKeyState(SDLK_BACKSPACE, select);
#endif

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
    for (int i = 0; i < n_joy; ++i) {
        if (js[i].handle) {
            SDL_JoystickClose(js[i].handle);
            js[i].handle = nullptr;
        }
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
	if (((k >> 10) & 0xFF) > 0)
	{
		/*
		REMEMBER
		That the joystick number starts from 1, but the array starts from 0
		*/
		int	j = k >> 10 & 0xFF;
		int b = k & 0xFF;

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
