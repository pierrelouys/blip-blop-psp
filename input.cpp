#include "bb_diag.h"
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
#include <cstdio>

#if defined(__PSP__)
#include <pspctrl.h>
#endif

#include "graphics.h"
#include "input.h"
#include "config.h"
#include "ben_debug.h"
#include "control_alias.h"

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
#if defined(__PSP__)
	// Use the Allegrex controller API as the authoritative PSP input source.
	// SDL2 PSP builds have differed in whether controller buttons are emitted
	// as keyboard, joystick, or game-controller events.
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
	BB_DiagPrintf( "[BB-DIAG] input.open: PSP direct controller polling enabled\n");
	fflush(stderr);

	// A Windows bb.cfg can contain keyboard bindings that have no physical
	// equivalent on PSP. Set Player 1 to the virtual keys mapped below.
	setAlias(ALIAS_P1_UP, DIK_UP);
	setAlias(ALIAS_P1_DOWN, DIK_DOWN);
	setAlias(ALIAS_P1_LEFT, DIK_LEFT);
	setAlias(ALIAS_P1_RIGHT, DIK_RIGHT);
	setAlias(ALIAS_P1_FIRE, DIK_LCONTROL);
	setAlias(ALIAS_P1_JUMP, DIK_LMENU);
	setAlias(ALIAS_P1_SUPER, DIK_SPACE);
#endif

#if !defined(__PSP__)
	SDL_JoystickEventState(SDL_TRUE);

	this->n_joy = SDL_NumJoysticks();
	if (this->n_joy < 0) this->n_joy = 0;
	if (this->n_joy > MAX_JOY) this->n_joy = MAX_JOY;
#if defined(__PSP__)
	BB_DiagPrintf( "[BB-DIAG] input.open: SDL_NumJoysticks=%d\n", this->n_joy);
	fflush(stderr);
#endif

	for (int i = 0; i < n_joy; i++)
	{
		js[i].handle = SDL_JoystickOpen(i);
		const char *joyName = js[i].handle ? SDL_JoystickName(js[i].handle) : 0;
		if (joyName) {
			strncpy(this->js[i].name, joyName, sizeof(this->js[i].name) - 1);
			this->js[i].name[sizeof(this->js[i].name) - 1] = '\0';
		} else {
			this->js[i].name[0] = '\0';
		}

		memset(this->js[i].buttons, 0, sizeof(this->js[i].buttons));
		memset(&this->js[i].directions, 0, sizeof(this->js[i].directions));
#if defined(__PSP__)
		BB_DiagPrintf( "[BB-DIAG] input.open: joystick[%d]=%p name='%s'\n", i,
		        (void*)js[i].handle, this->js[i].name);
		fflush(stderr);
#endif
	}
#else
	// The PSP has a fixed built-in controller. Keep the legacy joystick table
	// empty; input->update reads sceCtrl directly and preserves the accepted
	// v10 virtual-key mapping used by menus and gameplay.
	this->n_joy = 0;
	for (int i = 0; i < MAX_JOY; ++i) {
		js[i].handle = NULL;
		js[i].name[0] = '\0';
		memset(js[i].buttons, 0, sizeof(js[i].buttons));
		memset(&js[i].directions, 0, sizeof(js[i].directions));
	}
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
#if !defined(__PSP__)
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

		if (e.type == SDL_JOYBUTTONDOWN)
		{
			js[e.jbutton.which].buttons[e.jbutton.button] = 1;
		}
		if (e.type == SDL_JOYBUTTONUP)
		{
			js[e.jbutton.which].buttons[e.jbutton.button] = 0;
		}
		if (e.type == SDL_JOYHATMOTION)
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

		if (e.type == SDL_JOYAXISMOTION)
		{
		
			/* Horizontal movement */

			if (e.jaxis.axis == 0)
			{
				if (e.jaxis.value < -DEAD_ZONE)
				{
					js[e.jhat.which].directions.left = 1;
					js[e.jhat.which].directions.right = 0;
				}

				else if (e.jaxis.value > DEAD_ZONE)
				{
					js[e.jhat.which].directions.right = 1;
					js[e.jhat.which].directions.left = 0;
				}

				else
				{
					js[e.jhat.which].directions.left = 0;
					js[e.jhat.which].directions.right = 0;
				}
			}

			/* Vertical movement */

			if (e.jaxis.axis == 1)
			{
				if (e.jaxis.value < -DEAD_ZONE)
				{
					js[e.jhat.which].directions.up = 1;
					js[e.jhat.which].directions.down = 0;
				}

				else if (e.jaxis.value > DEAD_ZONE)
				{
					js[e.jhat.which].directions.down = 1;
					js[e.jhat.which].directions.up = 0;
				}

				else
				{
					js[e.jhat.which].directions.up = 0;
					js[e.jhat.which].directions.down = 0;
				}
			}
		}

	}

#endif // !__PSP__

#if defined(__PSP__)
	// Poll the PSP controller and write the physical state to the virtual keys
	// consumed by the legacy menu and gameplay code.
	SceCtrlData pad;
	memset(&pad, 0, sizeof(pad));
	int ctrlRead = sceCtrlPeekBufferPositive(&pad, 1);
	if (ctrlRead > 0) {
		const unsigned int b = (unsigned int)pad.Buttons;
		const bool up = (b & PSP_CTRL_UP) || pad.Ly < (128 - 45);
		const bool down = (b & PSP_CTRL_DOWN) || pad.Ly > (128 + 45);
		const bool left = (b & PSP_CTRL_LEFT) || pad.Lx < (128 - 45);
		const bool right = (b & PSP_CTRL_RIGHT) || pad.Lx > (128 + 45);
		const bool cross = (b & PSP_CTRL_CROSS) != 0;
		const bool circle = (b & PSP_CTRL_CIRCLE) != 0;
		const bool triangle = (b & PSP_CTRL_TRIANGLE) != 0;
		const bool square = (b & PSP_CTRL_SQUARE) != 0;
		const bool start = (b & PSP_CTRL_START) != 0;
		const bool select = (b & PSP_CTRL_SELECT) != 0;

		// Mirror physical PSP buttons into the SDL key symbols consumed by the
		// legacy game and menu code. Preserve the keyboard/special-key storage
		// convention used by scanKey().
		const auto setVirtualKey = [this](SDL_Keycode key, bool pressed) {
			if ((unsigned int)key < 255u)
				buffer[(unsigned int)key] = pressed ? 1 : 0;
			else
				specialsbuffer[(unsigned int)key & 0xFFFu] = pressed ? 1 : 0;
		};
		setVirtualKey(SDLK_UP, up);
		setVirtualKey(SDLK_DOWN, down);
		setVirtualKey(SDLK_LEFT, left);
		setVirtualKey(SDLK_RIGHT, right);
		setVirtualKey(SDLK_RETURN, cross);
		setVirtualKey(SDLK_PAUSE, start); // Start opens the pause menu.
		setVirtualKey(SDLK_ESCAPE, start); // Start also resumes/closes the pause menu.
		setVirtualKey(SDLK_LCTRL, cross);
		setVirtualKey(SDLK_MENU, triangle);
		setVirtualKey(SDLK_SPACE, square); // Cow bomb: Square, distinct from Jump (Triangle).
		setVirtualKey(SDLK_ESCAPE, circle);
		setVirtualKey(SDLK_F12, select && logging_to_file); // Debug god mode is opt-in with file logging.
		setVirtualKey(SDLK_TAB, square);
		setVirtualKey(SDLK_LALT, circle);

		// Log only meaningful state changes; analog-stick noise won't flood the
		// PPSSPP log. Direction bits: up=1, down=2, left=4, right=8.
		const unsigned char directions = (up ? 1 : 0) | (down ? 2 : 0) |
		                                 (left ? 4 : 0) | (right ? 8 : 0);
		static unsigned int lastButtons = 0xFFFFFFFFu;
		static unsigned char lastDirections = 0xFF;
		if (b != lastButtons || directions != lastDirections) {
			BB_DiagPrintf( "[BB-DIAG] input.pad: buttons=0x%08lx directions=0x%02x analog=(%u,%u) result=%d\n",
			        (unsigned long)b, (unsigned int)directions,
			        (unsigned int)pad.Lx, (unsigned int)pad.Ly, ctrlRead);
			fflush(stderr);
			lastButtons = b;
			lastDirections = directions;
		}
	} else {
		static bool warnedNoCtrl = false;
		if (!warnedNoCtrl) {
			BB_DiagPrintf( "[BB-DIAG] input.pad: sceCtrlPeekBufferPositive returned %d\n", ctrlRead);
			fflush(stderr);
			warnedNoCtrl = true;
		}
	}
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

unsigned int Input::waitKey(unsigned int cancelKey)
{
	unsigned int	key = 0;

	while (1)
	{
		update();
		// Menus can cancel a blocking key capture without binding the cancel key.
		if (cancelKey != 0 && scanKey(cancelKey))
			return 0;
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
	if ((k >> 10) & 0xFF > 0)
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
