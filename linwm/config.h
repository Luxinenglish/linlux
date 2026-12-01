/* config.h — personnalise linwm ici, puis recompile avec « make ».
 * (Comme dans dwm : la configuration, c'est du code C.) */

/* Touche principale : Super (la touche Windows).
 * Le test dans une fenêtre utilise Alt (voir Makefile, cible linwm-test). */
#ifndef MODKEY
#define MODKEY Mod4Mask
#endif

#ifndef TERMINAL
#define TERMINAL "x-terminal-emulator"
#endif

/* Apparence
 * (sur un écran haute résolution, borderpx, gappx et barpad sont
 *  automatiquement multipliés par 2, et la police grandit toute seule) */
static const char *fontname  = "Noto Sans:size=10:style=Bold";
static int         borderpx  = 2;     /* épaisseur des bordures      */
static int         gappx     = 8;     /* espace entre les fenêtres   */
static int         barpad    = 8;     /* marge du texte dans la barre */
static const float mfact_def = 0.55;  /* part de l'écran pour la fenêtre principale */

/* Couleurs (assorties au fond d'écran Linlux) */
static const char *col_bg       = "#121830";  /* fond de la barre            */
static const char *col_fg       = "#c8d4f0";  /* texte de la barre           */
static const char *col_selbg    = "#2b6ea0";  /* bureau actif                */
static const char *col_selfg    = "#ffffff";
static const char *col_bfocus   = "#5fa8e0";  /* bordure fenêtre active      */
static const char *col_bnormal  = "#2a3350";  /* bordure fenêtres inactives  */

/* Commandes */
static const char *termcmd[] = { TERMINAL, NULL };
static const char *menucmd[] = { "dmenu_run", "-fn", "Noto Sans-10",
	"-nb", "#121830", "-nf", "#c8d4f0", "-sb", "#2b6ea0", "-sf", "#ffffff", NULL };

/* Touches de fonction (son, luminosité, lecture, capture d'écran) */
#define SON   "@DEFAULT_AUDIO_SINK@"
#define MICRO "@DEFAULT_AUDIO_SOURCE@"
static const char *volplus[]  = { "wpctl", "set-volume", "-l", "1.0", SON, "5%+", NULL };
static const char *volmoins[] = { "wpctl", "set-volume", SON, "5%-", NULL };
static const char *volmuet[]  = { "wpctl", "set-mute", SON, "toggle", NULL };
static const char *micmuet[]  = { "wpctl", "set-mute", MICRO, "toggle", NULL };
static const char *lumplus[]  = { "brightnessctl", "-q", "set", "5%+", NULL };
static const char *lummoins[] = { "brightnessctl", "-q", "-n", "set", "5%-", NULL };
static const char *lecture[]  = { "playerctl", "play-pause", NULL };
static const char *suivant[]  = { "playerctl", "next", NULL };
static const char *precedent[] = { "playerctl", "previous", NULL };
static const char *arret[]    = { "playerctl", "stop", NULL };
static const char *ecrans[]   = { "arandr", NULL };
static const char *avion[]    = { "linlux-fn", "avion", NULL };
static const char *pavetact[] = { "linlux-fn", "pave-tactile", NULL };
static const char *calcul[]   = { "gnome-calculator", NULL };
static const char *capture[]  = { "xfce4-screenshooter", NULL };
static const char *capturezone[] = { "xfce4-screenshooter", "-r", NULL };

/* Double appui sur Super : recherche d'applis (comme Spotlight sur Mac).
 * Le test dans une fenêtre utilise un double appui sur Alt. */
#ifndef TAPKEY
#define TAPKEY XK_Super_L, XK_Super_R
#endif
static const KeySym tapkeys[] = { TAPKEY };
static const char *searchcmd[] = { "linlux-recherche", NULL };

/* Paramètres (Super + I) et menu rapide (clic en haut à droite de la barre) */
static const char *paramcmd[] = { "linlux-parametres", NULL };
static const char *menurapidecmd[] = { "linlux-parametres", "--menu", NULL };
static const Time doubletap = 400;   /* délai max entre les deux appuis (ms) */

/* Raccourcis clavier.
 * Les touches sont reconnues par leur position physique : les chiffres
 * fonctionnent aussi en AZERTY sans appuyer sur Maj. */
#define BUREAU(TOUCHE, N) \
	{ MODKEY,           TOUCHE, view,     {.i = N} }, \
	{ MODKEY|ShiftMask, TOUCHE, sendtows, {.i = N} },

static const Key keys[] = {
	/* modificateur      touche        fonction          argument */
	{ MODKEY,            XK_Return,    spawn,            {.v = termcmd} },
	{ MODKEY,            XK_KP_Enter,  spawn,            {.v = termcmd} },  /* Entrée du pavé numérique */
	{ ControlMask|Mod1Mask, XK_t,      spawn,            {.v = termcmd} },  /* comme sous Ubuntu */
	{ MODKEY,            XK_d,         spawn,            {.v = menucmd} },
	{ MODKEY,            XK_i,         spawn,            {.v = paramcmd} },
	{ MODKEY,            XK_q,         killclient,       {0} },
	{ MODKEY,            XK_j,         focusstack,       {.i = +1} },
	{ MODKEY,            XK_k,         focusstack,       {.i = -1} },
	{ MODKEY|ShiftMask,  XK_j,         movestack,        {.i = +1} },
	{ MODKEY|ShiftMask,  XK_k,         movestack,        {.i = -1} },
	{ MODKEY,            XK_h,         setmfact,         {.f = -0.05} },
	{ MODKEY,            XK_l,         setmfact,         {.f = +0.05} },
	{ MODKEY|ShiftMask,  XK_Return,    zoom,             {0} },
	{ MODKEY,            XK_m,         togglemonocle,    {0} },
	{ MODKEY,            XK_t,         cyclelayout,      {0} },
	{ MODKEY,            XK_r,         rotatesplit,      {0} },
	{ MODKEY,            XK_space,     togglefloating,   {0} },
	{ MODKEY,            XK_Left,      snapdir,          {.i = 0} },  /* remettre / déplacer la fenêtre */
	{ MODKEY,            XK_Right,     snapdir,          {.i = 1} },
	{ MODKEY,            XK_Up,        snapdir,          {.i = 2} },
	{ MODKEY,            XK_Down,      snapdir,          {.i = 3} },
	{ MODKEY,            XK_f,         togglefullscreen, {0} },
	{ MODKEY,            XK_s,         togglesticky,     {0} },  /* épingler sur tous les bureaux */
	{ MODKEY,            XK_o,         focusmon,         {.i = +1} },  /* écran suivant */
	{ MODKEY|ShiftMask,  XK_o,         sendtomon,        {.i = +1} },  /* fenêtre -> écran suivant */
	{ MODKEY|ShiftMask,  XK_e,         quit,             {0} },
	{ MODKEY|ShiftMask,  XK_r,         restartwm,        {0} },
	/* touches de fonction (Fn + F1…F12 sur un portable), dans l'ordre du clavier */
	{ 0,                 XF86XK_AudioMute,         spawn, {.v = volmuet} },   /* F1  */
	{ 0,                 XF86XK_AudioLowerVolume,  spawn, {.v = volmoins} },  /* F2  */
	{ 0,                 XF86XK_AudioRaiseVolume,  spawn, {.v = volplus} },   /* F3  */
	{ 0,                 XF86XK_AudioMicMute,      spawn, {.v = micmuet} },   /* F4  */
	{ 0,                 XF86XK_MonBrightnessDown, spawn, {.v = lummoins} },  /* F5  */
	{ 0,                 XF86XK_MonBrightnessUp,   spawn, {.v = lumplus} },   /* F6  */
	{ 0,                 XF86XK_Display,           spawn, {.v = ecrans} },    /* F7  écrans */
	{ 0,                 XF86XK_RFKill,            spawn, {.v = avion} },     /* F8  mode avion */
	{ 0,                 XF86XK_WLAN,              spawn, {.v = avion} },
	{ 0,                 XF86XK_TouchpadToggle,    spawn, {.v = pavetact} },  /* F10 pavé tactile */
	{ ControlMask|Mod4Mask, XF86XK_TouchpadToggle, spawn, {.v = pavetact} },  /* (envoyé ainsi par certains portables) */
	{ 0,                 XF86XK_Calculator,        spawn, {.v = calcul} },    /* F12 */
	/* touches multimédia */
	{ 0,                 XF86XK_AudioPlay,         spawn, {.v = lecture} },
	{ 0,                 XF86XK_AudioPause,        spawn, {.v = lecture} },
	{ 0,                 XF86XK_AudioNext,         spawn, {.v = suivant} },
	{ 0,                 XF86XK_AudioPrev,         spawn, {.v = precedent} },
	{ 0,                 XF86XK_AudioStop,         spawn, {.v = arret} },
	{ 0,                 XF86XK_Search,            spawn, {.v = searchcmd} },
	{ 0,                 XK_Print,                 spawn, {.v = capture} },
	{ ShiftMask,         XK_Print,                 spawn, {.v = capturezone} },
	BUREAU(XK_1, 0) BUREAU(XK_2, 1) BUREAU(XK_3, 2)
	BUREAU(XK_4, 3) BUREAU(XK_5, 4) BUREAU(XK_6, 5)
	BUREAU(XK_7, 6) BUREAU(XK_8, 7) BUREAU(XK_9, 8)
};
