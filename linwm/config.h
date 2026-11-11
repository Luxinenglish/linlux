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

/* Apparence */
static const char *fontname  = "Noto Sans:size=10:style=Bold";
static const int   borderpx  = 2;     /* épaisseur des bordures      */
static const int   gappx     = 8;     /* espace entre les fenêtres   */
static const int   barpad    = 8;     /* marge du texte dans la barre */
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
	{ MODKEY,            XK_f,         togglefullscreen, {0} },
	{ MODKEY|ShiftMask,  XK_e,         quit,             {0} },
	{ MODKEY|ShiftMask,  XK_r,         restartwm,        {0} },
	BUREAU(XK_1, 0) BUREAU(XK_2, 1) BUREAU(XK_3, 2)
	BUREAU(XK_4, 3) BUREAU(XK_5, 4) BUREAU(XK_6, 5)
	BUREAU(XK_7, 6) BUREAU(XK_8, 7) BUREAU(XK_9, 8)
};
