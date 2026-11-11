/* linwm — le gestionnaire de fenêtres en mosaïque de Linlux.
 *
 * Principe d'un gestionnaire de fenêtres X11 :
 *   1. On demande au serveur X de nous prévenir (SubstructureRedirect) dès
 *      qu'une application veut afficher (MapRequest) ou déplacer
 *      (ConfigureRequest) une fenêtre.
 *   2. C'est nous qui décidons où elle va : on calcule une mosaïque
 *      (une grande fenêtre « principale » à gauche, les autres empilées
 *      à droite) puis on place chaque fenêtre.
 *   3. On réagit au clavier (raccourcis) et à la souris (focus, déplacement).
 *
 * Les fenêtres des autres bureaux ne sont pas cachées : elles sont
 * simplement déplacées hors de l'écran (comme le fait dwm).
 */
#include <X11/Xatom.h>
#include <X11/Xft/Xft.h>
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define VERSION   "0.1"
#define NUM_WS    9
#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CLEANMASK(m) ((m) & ~(numlockmask | LockMask) & \
	(ShiftMask | ControlMask | Mod1Mask | Mod2Mask | Mod3Mask | Mod4Mask | Mod5Mask))

typedef union {
	int i;
	float f;
	const void *v;
} Arg;

typedef struct {
	unsigned int mod;
	KeySym sym;
	void (*func)(const Arg *);
	Arg arg;
} Key;

typedef struct Client Client;
typedef struct Node Node;

/* Arbre de découpage (disposition [+]) : chaque nœud est soit une feuille
 * (une fenêtre), soit une découpe en deux parties a et b. */
struct Node {
	Node *parent, *a, *b;
	Client *c;    /* non NULL = feuille                                  */
	float ratio;  /* part de a dans la découpe                           */
	int vert;     /* 1 = côte à côte, 0 = l'une au-dessus de l'autre.
	                 Choisi à la création, puis fixe (sauf Super+R).  */
	int x, y, w, h;  /* place à l'écran (calculée par bspnode)        */
};

struct Client {
	Window win;
	char name[256];
	int x, y, w, h;      /* géométrie actuelle (sans la bordure) */
	int fx, fy, fw, fh;  /* géométrie quand la fenêtre flotte    */
	int ws;              /* bureau (0 à 8)                       */
	int floating, fullscreen;
	Node *leaf;          /* place dans l'arbre de découpe */
	Client *next;
};

enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMLast };
enum { LayoutBSP, LayoutDwindle, LayoutTile, LayoutMonocle, LayoutLast };  /* dispositions */
enum { NetSupported, NetWMName, NetWMState, NetWMFullscreen, NetActiveWindow,
       NetWMWindowType, NetWMWindowTypeDialog, NetWMCheck, NetClientList, NetLast };

/* Actions déclenchées par les raccourcis (utilisées dans config.h) */
static void spawn(const Arg *arg);
static void killclient(const Arg *arg);
static void focusstack(const Arg *arg);
static void movestack(const Arg *arg);
static void setmfact(const Arg *arg);
static void zoom(const Arg *arg);
static void togglemonocle(const Arg *arg);
static void cyclelayout(const Arg *arg);
static void rotatesplit(const Arg *arg);
static void togglefloating(const Arg *arg);
static void togglefullscreen(const Arg *arg);
static void view(const Arg *arg);
static void sendtows(const Arg *arg);
static void quit(const Arg *arg);
static void restartwm(const Arg *arg);

/* Fonctions internes */
static void arrange(void);
static void drawbar(void);
static void focus(Client *c);
static void handle(XEvent *e);
static void restack(void);

#include "config.h"

static Display *dpy;
static Window root, barwin, wmcheckwin;
static int screen, sw, sh, bh;
static int running = 1;
static int restart = 0;  /* relancer linwm au lieu de quitter */
static int curws = 0;
static float mfact[NUM_WS];
static int layout[NUM_WS];      /* disposition de chaque bureau */
static int prevlayout[NUM_WS];  /* pour revenir du mode monocle  */
static Client *clients = NULL;
static Client *sel[NUM_WS];
static Node *tree[NUM_WS];      /* arbre de découpe de chaque bureau */
static unsigned int numlockmask = 0;
static KeyCode keycodes[LENGTH(keys)];
static XftFont *xfont;
static XftColor cbg, cfg, cselbg, cselfg, cbfocus, cbnormal;
static Pixmap barpm;
static XftDraw *bardraw;
static GC gc;
static Cursor cursor, curmove, curhresize, curvresize, curresize;
static Cursor rootcur;          /* curseur actuellement affiché sur le fond */
static int tilediv = -1;        /* x de la séparation en mode principale + pile */
static Time lastmotion = 0;     /* pour limiter le rafraîchissement pendant un glisser */
static char status[256] = "linwm " VERSION;
static Atom wmatom[WMLast], netatom[NetLast], utf8string;

/* ------------------------------------------------------------------ */
/* Utilitaires                                                         */
/* ------------------------------------------------------------------ */

static void
die(const char *msg)
{
	fprintf(stderr, "linwm : %s\n", msg);
	exit(1);
}

/* Les fenêtres peuvent disparaître à tout moment (une appli se ferme pendant
 * qu'on la déplace) : ces erreurs sont normales, on les ignore. */
static int
xerror(Display *d, XErrorEvent *ee)
{
	char buf[128];

	if (ee->error_code == BadWindow
	|| (ee->request_code == X_SetInputFocus && ee->error_code == BadMatch)
	|| (ee->request_code == X_ConfigureWindow && ee->error_code == BadMatch)
	|| (ee->request_code == X_GrabButton && ee->error_code == BadAccess)
	|| (ee->request_code == X_GrabKey && ee->error_code == BadAccess))
		return 0;
	XGetErrorText(d, ee->error_code, buf, sizeof buf);
	fprintf(stderr, "linwm : erreur X ignorée : %s (requête %d)\n", buf, ee->request_code);
	return 0;
}

static int
xerrorstart(Display *d, XErrorEvent *ee)
{
	(void)d; (void)ee;
	die("un autre gestionnaire de fenêtres tourne déjà");
	return -1;
}

static Client *
wintoclient(Window w)
{
	Client *c;

	for (c = clients; c; c = c->next)
		if (c->win == w)
			return c;
	return NULL;
}

static int
istiled(Client *c)
{
	return c->ws == curws && !c->floating && !c->fullscreen;
}

static Atom
getatomprop(Window w, Atom prop)
{
	Atom da, atom = None;
	int di;
	unsigned long nitems, after;
	unsigned char *p = NULL;

	if (XGetWindowProperty(dpy, w, prop, 0L, 1L, False, XA_ATOM,
	                       &da, &di, &nitems, &after, &p) == Success && p) {
		if (nitems > 0)
			atom = *(Atom *)p;
		XFree(p);
	}
	return atom;
}

static int
gettextprop(Window w, Atom atom, char *text, unsigned int size)
{
	XTextProperty prop;
	char **list = NULL;
	int n;

	text[0] = '\0';
	if (!XGetTextProperty(dpy, w, &prop, atom) || !prop.nitems)
		return 0;
	if (prop.encoding == XA_STRING || prop.encoding == utf8string) {
		strncpy(text, (char *)prop.value, size - 1);
	} else if (XmbTextPropertyToTextList(dpy, &prop, &list, &n) >= Success && n > 0 && *list) {
		strncpy(text, *list, size - 1);
		XFreeStringList(list);
	}
	text[size - 1] = '\0';
	XFree(prop.value);
	return text[0] != '\0';
}

static void
updatetitle(Client *c)
{
	if (!gettextprop(c->win, netatom[NetWMName], c->name, sizeof c->name))
		gettextprop(c->win, XA_WM_NAME, c->name, sizeof c->name);
	if (!c->name[0])
		strcpy(c->name, "(sans nom)");
}

static void
updatestatus(void)
{
	if (!gettextprop(root, XA_WM_NAME, status, sizeof status))
		strcpy(status, "linwm " VERSION);
	/* « xsetroot -name linwm:restart » relance linwm (utilisé par linwm-dev) */
	if (!strcmp(status, "linwm:restart")) {
		restartwm(NULL);
		return;
	}
	drawbar();
}

/* Envoie un message ICCCM (ex. « ferme-toi poliment ») si l'appli le gère */
static int
sendevent(Client *c, Atom proto)
{
	Atom *protocols;
	int n, exists = 0;
	XEvent ev;

	if (XGetWMProtocols(dpy, c->win, &protocols, &n)) {
		while (!exists && n--)
			exists = protocols[n] == proto;
		XFree(protocols);
	}
	if (exists) {
		memset(&ev, 0, sizeof ev);
		ev.type = ClientMessage;
		ev.xclient.window = c->win;
		ev.xclient.message_type = wmatom[WMProtocols];
		ev.xclient.format = 32;
		ev.xclient.data.l[0] = proto;
		ev.xclient.data.l[1] = CurrentTime;
		XSendEvent(dpy, c->win, False, NoEventMask, &ev);
	}
	return exists;
}

static void
setclientstate(Client *c, long state)
{
	long data[] = { state, None };

	XChangeProperty(dpy, c->win, wmatom[WMState], wmatom[WMState], 32,
	                PropModeReplace, (unsigned char *)data, 2);
}

static void
updateclientlist(void)
{
	Client *c;

	XDeleteProperty(dpy, root, netatom[NetClientList]);
	for (c = clients; c; c = c->next)
		XChangeProperty(dpy, root, netatom[NetClientList], XA_WINDOW, 32,
		                PropModeAppend, (unsigned char *)&c->win, 1);
}

/* Prochaine fenêtre visible dans la liste (dir = +1 ou -1), en boucle */
static Client *
neighbour(Client *s, int dir, int tiledonly)
{
	Client *c = NULL, *i;

#define OK(x) ((x)->ws == curws && (!tiledonly || istiled(x)))
	if (dir > 0) {
		for (c = s->next; c && !OK(c); c = c->next);
		if (!c)
			for (c = clients; c && !OK(c); c = c->next);
	} else {
		for (i = clients; i != s; i = i->next)
			if (OK(i))
				c = i;
		if (!c)
			for (; i; i = i->next)
				if (OK(i))
					c = i;
	}
#undef OK
	return c;
}

/* Ajoute une fenêtre dans l'arbre : elle coupe en deux la fenêtre active
 * (ou la dernière fenêtre si aucune n'est active).
 *
 *   avant :  [ 1 ]      après :   [ 1 | 2 ]   (2 = nouvelle)
 */
static void
treeinsert(Client *c)
{
	Node *leaf, *t, *s;
	Client *f = sel[c->ws];

	if (!(leaf = calloc(1, sizeof *leaf)))
		die("plus de mémoire");
	leaf->c = c;
	c->leaf = leaf;
	if (!tree[c->ws]) {
		tree[c->ws] = leaf;
		return;
	}
	if (f && f != c && f->leaf && f->ws == c->ws)
		t = f->leaf;
	else
		for (t = tree[c->ws]; !t->c; t = t->b);
	if (!(s = calloc(1, sizeof *s)))
		die("plus de mémoire");
	s->ratio = 0.5;
	/* sens de la découpe : selon la forme actuelle de la fenêtre coupée
	 * (plus large que haute -> côte à côte) ; il ne changera plus ensuite */
	if (t->w > 0)
		s->vert = t->w >= t->h;
	else
		s->vert = t->parent ? !t->parent->vert : 1;
	s->parent = t->parent;
	s->a = t;
	s->b = leaf;
	if (!t->parent)
		tree[c->ws] = s;
	else if (t->parent->a == t)
		t->parent->a = s;
	else
		t->parent->b = s;
	t->parent = s;
	leaf->parent = s;
}

/* Retire une fenêtre de l'arbre : sa voisine récupère toute la place */
static void
treeremove(Client *c)
{
	Node *l = c->leaf, *p, *sib;

	if (!l)
		return;
	if (!(p = l->parent)) {
		tree[c->ws] = NULL;
	} else {
		sib = p->a == l ? p->b : p->a;
		sib->parent = p->parent;
		if (!p->parent)
			tree[c->ws] = sib;
		else if (p->parent->a == p)
			p->parent->a = sib;
		else
			p->parent->b = sib;
		free(p);
	}
	free(l);
	c->leaf = NULL;
}

/* Échange deux fenêtres dans la liste chaînée (marche aussi si voisines) */
static void
swapclients(Client *a, Client *b)
{
	Client **pa, **pb, *tmp;

	for (pa = &clients; *pa != a; pa = &(*pa)->next);
	for (pb = &clients; *pb != b; pb = &(*pb)->next);
	*pa = b;
	*pb = a;
	tmp = a->next;
	a->next = b->next;
	b->next = tmp;
	if (a->leaf && b->leaf) {  /* et aussi leurs places dans l'arbre */
		Node *n = a->leaf;
		a->leaf = b->leaf;
		b->leaf = n;
		a->leaf->c = a;
		b->leaf->c = b;
	}
}

/* ------------------------------------------------------------------ */
/* Placement des fenêtres                                              */
/* ------------------------------------------------------------------ */

/* Dit à l'appli où elle est (obligatoire selon la norme ICCCM) */
static void
configure(Client *c)
{
	XConfigureEvent ce;

	memset(&ce, 0, sizeof ce);
	ce.type = ConfigureNotify;
	ce.display = dpy;
	ce.event = c->win;
	ce.window = c->win;
	ce.x = c->x;
	ce.y = c->y;
	ce.width = c->w;
	ce.height = c->h;
	ce.border_width = c->fullscreen ? 0 : borderpx;
	ce.above = None;
	XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
}

static void
resize(Client *c, int x, int y, int w, int h)
{
	XWindowChanges wc;

	c->x = wc.x = x;
	c->y = wc.y = y;
	c->w = wc.width = MAX(w, 1);
	c->h = wc.height = MAX(h, 1);
	wc.border_width = c->fullscreen ? 0 : borderpx;
	XConfigureWindow(dpy, c->win, CWX | CWY | CWWidth | CWHeight | CWBorderWidth, &wc);
	configure(c);
}

/* Disposition « arbre » [+] (par défaut) : on parcourt l'arbre de découpe.
 * Chaque découpe garde le sens choisi à sa création (voir treeinsert). */
static void
bspnode(Node *n, int x, int y, int w, int h)
{
	n->x = x; n->y = y; n->w = w; n->h = h;
	if (n->c) {
		if (!n->c->fullscreen)
			resize(n->c, x, y, w - 2 * borderpx, h - 2 * borderpx);
		return;
	}
	if (n->vert) {             /* côte à côte */
		int aw = (int)((w - gappx) * n->ratio);
		bspnode(n->a, x, y, aw, h);
		bspnode(n->b, x + aw + gappx, y, w - aw - gappx, h);
	} else {                   /* l'une au-dessus de l'autre */
		int ah = (int)((h - gappx) * n->ratio);
		bspnode(n->a, x, y, w, ah);
		bspnode(n->b, x, y + ah + gappx, w, h - ah - gappx);
	}
}

static void
bsp(int n, int x, int y, int w, int h)
{
	(void)n;
	if (tree[curws])
		bspnode(tree[curws], x, y, w, h);
}

/* Disposition « dwindle » [@] : chaque fenêtre coupe l'espace
 * restant en deux, dans le sens le plus long. La 1re coupe utilise mfact
 * (Super+H/L), les suivantes coupent en deux parts égales.
 *
 *   +-----+-----+
 *   |     |  2  |
 *   |  1  +--+--+
 *   |     | 3| 4|
 *   +-----+--+--+
 */
static void
dwindle(int n, int x, int y, int w, int h)
{
	Client *c;
	int i = 0, bw2 = 2 * borderpx;

	for (c = clients; c; c = c->next) {
		if (!istiled(c))
			continue;
		if (i < n - 1) {
			float r = i == 0 ? mfact[curws] : 0.5;
			if (w >= h) {  /* plus large que haut : coupe verticale */
				int cw = (int)((w - gappx) * r);
				resize(c, x, y, cw - bw2, h - bw2);
				x += cw + gappx;
				w -= cw + gappx;
			} else {       /* plus haut que large : coupe horizontale */
				int ch = (int)((h - gappx) * r);
				resize(c, x, y, w - bw2, ch - bw2);
				y += ch + gappx;
				h -= ch + gappx;
			}
		} else {
			resize(c, x, y, w - bw2, h - bw2);
		}
		i++;
	}
}

/* Disposition « principale + pile » (comme dwm) :
 *
 *   +-----------+------+
 *   |           |  2   |
 *   |     1     +------+
 *   | principale|  3   |
 *   +-----------+------+
 */
static void
tile(int n, int x, int y, int w, int h)
{
	Client *c;
	int i = 0, bw2 = 2 * borderpx, sy = y;
	int mw = n > 1 ? (int)((w - gappx) * mfact[curws]) : w;

	tilediv = n > 1 ? x + mw : -1;
	for (c = clients; c; c = c->next) {
		if (!istiled(c))
			continue;
		if (i == 0) {
			resize(c, x, y, mw - bw2, h - bw2);
		} else {
			int remaining = n - i;  /* fenêtres de la pile pas encore placées */
			int hh = (y + h - sy - gappx * (remaining - 1)) / remaining;
			resize(c, x + mw + gappx, sy, w - mw - gappx - bw2, hh - bw2);
			sy += hh + gappx;
		}
		i++;
	}
}

/* Mode monocle : toutes les fenêtres en grand, une seule visible à la fois */
static void
monocle(int n, int x, int y, int w, int h)
{
	Client *c;

	(void)n;
	for (c = clients; c; c = c->next)
		if (istiled(c))
			resize(c, x, y, w - 2 * borderpx, h - 2 * borderpx);
}

/* Le cœur du gestionnaire : place toutes les fenêtres du bureau courant */
static void
arrange(void)
{
	static void (*layouts[])(int, int, int, int, int) = { bsp, dwindle, tile, monocle };
	Client *c;
	int n = 0;

	/* l'arbre contient toutes les fenêtres non flottantes */
	for (c = clients; c; c = c->next) {
		if (!c->floating && !c->leaf)
			treeinsert(c);
		else if (c->floating && c->leaf)
			treeremove(c);
	}
	for (c = clients; c; c = c->next) {
		if (c->ws != curws)  /* autre bureau : on la pousse hors de l'écran */
			XMoveWindow(dpy, c->win, -(sw + c->w + 4 * borderpx), c->y);
		else if (c->fullscreen)
			resize(c, 0, 0, sw, sh);
		else if (c->floating)
			resize(c, c->fx, c->fy, c->fw, c->fh);
		else
			n++;
	}
	tilediv = -1;
	if (n > 0)
		layouts[layout[curws]](n, gappx, bh + gappx, sw - 2 * gappx, sh - bh - 2 * gappx);
	restack();
}

/* Ordre d'empilement : flottantes au-dessus, plein écran tout en haut */
static void
restack(void)
{
	Client *c, *s = sel[curws];
	XEvent ev;

	if (s && layout[curws] == LayoutMonocle && !s->floating)
		XRaiseWindow(dpy, s->win);
	for (c = clients; c; c = c->next)
		if (c->ws == curws && c->floating)
			XRaiseWindow(dpy, c->win);
	if (s && s->floating)
		XRaiseWindow(dpy, s->win);
	for (c = clients; c; c = c->next)
		if (c->ws == curws && c->fullscreen)
			XRaiseWindow(dpy, c->win);
	XSync(dpy, False);
	/* les fenêtres ont bougé sous la souris : on ignore ces « entrées »
	 * pour que le focus ne saute pas tout seul */
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
	drawbar();
}

static void
focus(Client *c)
{
	Client *old = sel[curws];

	if (!c || c->ws != curws) {
		c = old;
		if (!c || c->ws != curws)
			for (c = clients; c && c->ws != curws; c = c->next);
	}
	if (old && old != c)
		XSetWindowBorder(dpy, old->win, cbnormal.pixel);
	sel[curws] = c;
	if (c) {
		XSetWindowBorder(dpy, c->win, cbfocus.pixel);
		XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
		XChangeProperty(dpy, root, netatom[NetActiveWindow], XA_WINDOW, 32,
		                PropModeReplace, (unsigned char *)&c->win, 1);
		sendevent(c, wmatom[WMTakeFocus]);
	} else {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
		XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	}
	drawbar();
}

static void
setfullscreen(Client *c, int fs)
{
	if (fs == c->fullscreen)
		return;
	c->fullscreen = fs;
	if (fs)
		XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
		                PropModeReplace, (unsigned char *)&netatom[NetWMFullscreen], 1);
	else
		XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
		                PropModeReplace, (unsigned char *)0, 0);
	arrange();
}

/* ------------------------------------------------------------------ */
/* Gestion des fenêtres                                                */
/* ------------------------------------------------------------------ */

static void
manage(Window w, XWindowAttributes *wa)
{
	Client *c, **tail, *parent;
	Window trans = None;
	XSizeHints hints;
	long supplied;
	int fixed = 0;

	if (!(c = calloc(1, sizeof *c)))
		die("plus de mémoire");
	c->win = w;
	c->ws = curws;
	c->x = c->fx = wa->x;
	c->y = c->fy = wa->y;
	c->w = c->fw = wa->width;
	c->h = c->fh = wa->height;
	updatetitle(c);

	/* Les boîtes de dialogue et fenêtres de taille fixe flottent */
	if (XGetWMNormalHints(dpy, w, &hints, &supplied)
	&& (hints.flags & PMinSize) && (hints.flags & PMaxSize)
	&& hints.max_width > 0 && hints.max_width == hints.min_width
	&& hints.max_height == hints.min_height)
		fixed = 1;
	if ((XGetTransientForHint(dpy, w, &trans) && trans != None)
	|| getatomprop(w, netatom[NetWMWindowType]) == netatom[NetWMWindowTypeDialog]
	|| fixed) {
		c->floating = 1;
		if (trans != None && (parent = wintoclient(trans)))
			c->ws = parent->ws;
		c->fx = (sw - c->fw) / 2 - borderpx;
		c->fy = MAX(bh, bh + (sh - bh - c->fh) / 2 - borderpx);
	}

	XSetWindowBorder(dpy, w, cbnormal.pixel);
	XSelectInput(dpy, w, EnterWindowMask | PropertyChangeMask);
	/* On intercepte les clics pour donner le focus, puis on les « rejoue ».
	 * Seule la souris est figée pendant l'interception (GrabModeSync),
	 * jamais le clavier (GrabModeAsync) : sinon la frappe peut rester bloquée. */
	XGrabButton(dpy, AnyButton, AnyModifier, w, False, ButtonPressMask,
	            GrabModeSync, GrabModeAsync, None, None);

	for (tail = &clients; *tail; tail = &(*tail)->next);
	*tail = c;  /* nouvelle fenêtre en fin de pile */

	setclientstate(c, NormalState);
	updateclientlist();
	if (getatomprop(w, netatom[NetWMState]) == netatom[NetWMFullscreen])
		c->fullscreen = 1;
	arrange();
	XMapWindow(dpy, w);
	focus(c);
	restack();
}

static void
unmanage(Client *c, int destroyed)
{
	Client **tc;
	int i;

	for (tc = &clients; *tc && *tc != c; tc = &(*tc)->next);
	if (*tc)
		*tc = c->next;
	for (i = 0; i < NUM_WS; i++)
		if (sel[i] == c)
			sel[i] = NULL;
	if (!destroyed) {
		XGrabServer(dpy);
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		setclientstate(c, WithdrawnState);
		XSync(dpy, False);
		XUngrabServer(dpy);
	}
	treeremove(c);
	free(c);
	updateclientlist();
	focus(NULL);
	arrange();
}

/* Déplacer (clic gauche) ou redimensionner (clic droit) avec Mod enfoncé */
static void
mousedrag(Client *c, int button)
{
	XEvent ev;
	Window dw;
	int px, py, di, ox, oy, ow, oh;
	unsigned int dui;

	if (c->fullscreen)
		return;
	if (!c->floating) {
		c->floating = 1;
		c->fx = c->x; c->fy = c->y; c->fw = c->w; c->fh = c->h;
	}
	focus(c);
	arrange();
	if (XGrabPointer(dpy, root, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
	                 GrabModeAsync, GrabModeAsync, None, cursor, CurrentTime) != GrabSuccess)
		return;
	XQueryPointer(dpy, root, &dw, &dw, &px, &py, &di, &di, &dui);
	ox = c->fx; oy = c->fy; ow = c->fw; oh = c->fh;
	do {
		XMaskEvent(dpy, ButtonReleaseMask | PointerMotionMask | ExposureMask
		           | SubstructureRedirectMask, &ev);
		if (ev.type == MotionNotify) {
			int dx = ev.xmotion.x_root - px, dy = ev.xmotion.y_root - py;
			if (button == Button1) {
				c->fx = ox + dx;
				c->fy = oy + dy;
			} else {
				c->fw = MAX(ow + dx, 32);
				c->fh = MAX(oh + dy, 32);
			}
			resize(c, c->fx, c->fy, c->fw, c->fh);
		} else if (ev.type != ButtonRelease) {
			handle(&ev);
		}
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
	restack();
}

/* ------------------------------------------------------------------ */
/* Barre du haut                                                       */
/* ------------------------------------------------------------------ */

static int
textw(const char *s, int len)
{
	XGlyphInfo ext;

	XftTextExtentsUtf8(dpy, xfont, (const FcChar8 *)s, len, &ext);
	return ext.xOff;
}

/* Dessine un texte dans une case ; le coupe proprement s'il est trop long */
static void
drawtext(int x, int w, const char *s, XftColor *fg, XftColor *bg)
{
	int len = strlen(s);
	int ty = (bh - (xfont->ascent + xfont->descent)) / 2 + xfont->ascent;

	XSetForeground(dpy, gc, bg->pixel);
	XFillRectangle(dpy, barpm, gc, x, 0, w, bh);
	while (len > 0 && textw(s, len) > w - 2 * barpad) {
		len--;
		while (len > 0 && (s[len] & 0xC0) == 0x80)  /* ne pas couper un caractère UTF-8 */
			len--;
	}
	if (len > 0)
		XftDrawStringUtf8(bardraw, fg, xfont, x + barpad, ty, (const FcChar8 *)s, len);
}

static int
wslabelw(int i)
{
	char label[4];

	snprintf(label, sizeof label, "%d", i + 1);
	return textw(label, strlen(label)) + 2 * barpad;
}

static void
drawbar(void)
{
	Client *c, *s = sel[curws];
	char label[4];
	int i, x = 0, w, stw;
	static const char *symbols[] = { "[+]", "[@]", "[]=", "[M]" };
	const char *lsym = symbols[layout[curws]];

	/* 1. Les bureaux : actif en surbrillance, petit carré si occupé */
	for (i = 0; i < NUM_WS; i++) {
		int occupied = 0;
		for (c = clients; c; c = c->next)
			if (c->ws == i)
				occupied = 1;
		snprintf(label, sizeof label, "%d", i + 1);
		w = wslabelw(i);
		drawtext(x, w, label, i == curws ? &cselfg : &cfg, i == curws ? &cselbg : &cbg);
		if (occupied) {
			XSetForeground(dpy, gc, (i == curws ? &cselfg : &cfg)->pixel);
			XFillRectangle(dpy, barpm, gc, x + 3, 3, 4, 4);
		}
		x += w;
	}
	/* 2. La disposition */
	w = textw(lsym, strlen(lsym)) + 2 * barpad;
	drawtext(x, w, lsym, &cfg, &cbg);
	x += w;
	/* 3. Le texte d'état à droite (défini par « xsetroot -name ») */
	stw = textw(status, strlen(status)) + 2 * barpad;
	if (stw > sw - x)
		stw = sw - x;
	drawtext(sw - stw, stw, status, &cfg, &cbg);
	/* 4. Le titre de la fenêtre active au milieu */
	if (sw - stw - x > 0)
		drawtext(x, sw - stw - x, s ? s->name : "", s ? &cselfg : &cfg, &cbg);

	XCopyArea(dpy, barpm, barwin, gc, 0, 0, sw, bh, 0, 0);
}

static void
barclick(XButtonEvent *ev)
{
	int i, x = 0;

	for (i = 0; i < NUM_WS; i++) {
		x += wslabelw(i);
		if (ev->x < x) {
			Arg a = { .i = i };
			view(&a);
			return;
		}
	}
}

static void
createbar(void)
{
	XSetWindowAttributes wa;

	wa.override_redirect = True;
	wa.background_pixel = cbg.pixel;
	wa.event_mask = ButtonPressMask | ExposureMask;
	barwin = XCreateWindow(dpy, root, 0, 0, sw, bh, 0, DefaultDepth(dpy, screen),
	                       CopyFromParent, DefaultVisual(dpy, screen),
	                       CWOverrideRedirect | CWBackPixel | CWEventMask, &wa);
	XDefineCursor(dpy, barwin, cursor);
	XMapRaised(dpy, barwin);
	barpm = XCreatePixmap(dpy, root, sw, bh, DefaultDepth(dpy, screen));
	bardraw = XftDrawCreate(dpy, barpm, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen));
}

/* ------------------------------------------------------------------ */
/* Événements                                                          */
/* ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ */
/* Souris : redimensionner et déplacer en mosaïque                     */
/* ------------------------------------------------------------------ */

/* Position de la séparation d'une découpe (le début de l'espace entre a et b) */
static int
divpos(Node *n)
{
	return n->vert ? n->a->x + n->a->w : n->a->y + n->a->h;
}

/* Cherche la découpe dont l'espace de séparation se trouve sous (px, py) */
static Node *
splitat(Node *n, int px, int py)
{
	Node *r;

	if (!n || n->c)
		return NULL;
	if (n->vert) {
		if (px >= divpos(n) && px < n->b->x && py >= n->y && py < n->y + n->h)
			return n;
	} else {
		if (py >= divpos(n) && py < n->b->y && px >= n->x && px < n->x + n->w)
			return n;
	}
	if ((r = splitat(n->a, px, py)))
		return r;
	return splitat(n->b, px, py);
}

/* Fait glisser jusqu'à deux séparations : nx (verticale, suit la souris en x)
 * et ny (horizontale, suit en y). Utilisé pour l'arbre [+]. */
static void
dragsplits(Node *nx, Node *ny, int px, int py, Cursor cur)
{
	XEvent ev;
	int offx = nx ? divpos(nx) - px : 0;
	int offy = ny ? divpos(ny) - py : 0;
	float r;

	if (XGrabPointer(dpy, root, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
	                 GrabModeAsync, GrabModeAsync, None, cur, CurrentTime) != GrabSuccess)
		return;
	do {
		XMaskEvent(dpy, ButtonReleaseMask | PointerMotionMask | ExposureMask
		           | SubstructureRedirectMask, &ev);
		if (ev.type == MotionNotify) {
			if (ev.xmotion.time - lastmotion < 1000 / 60)  /* 60 images/s max */
				continue;
			lastmotion = ev.xmotion.time;
			if (nx) {
				r = (float)(ev.xmotion.x_root + offx - nx->x) / (nx->w - gappx);
				nx->ratio = r < 0.1 ? 0.1 : r > 0.9 ? 0.9 : r;
			}
			if (ny) {
				r = (float)(ev.xmotion.y_root + offy - ny->y) / (ny->h - gappx);
				ny->ratio = r < 0.1 ? 0.1 : r > 0.9 ? 0.9 : r;
			}
			arrange();
		} else if (ev.type != ButtonRelease) {
			handle(&ev);
		}
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
}

/* Fait glisser la séparation principale (dispositions []= et [@]) */
static void
dragmfact(void)
{
	XEvent ev;
	float f;

	if (XGrabPointer(dpy, root, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
	                 GrabModeAsync, GrabModeAsync, None, curhresize, CurrentTime) != GrabSuccess)
		return;
	do {
		XMaskEvent(dpy, ButtonReleaseMask | PointerMotionMask | ExposureMask
		           | SubstructureRedirectMask, &ev);
		if (ev.type == MotionNotify) {
			if (ev.xmotion.time - lastmotion < 1000 / 60)
				continue;
			lastmotion = ev.xmotion.time;
			f = (float)(ev.xmotion.x_root - gappx) / (sw - 3 * gappx);
			mfact[curws] = f < 0.1 ? 0.1 : f > 0.9 ? 0.9 : f;
			arrange();
		} else if (ev.type != ButtonRelease) {
			handle(&ev);
		}
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
}

/* Super + clic droit sur une fenêtre en mosaïque : déplace ses bords
 * les plus proches de la souris */
static void
resizetiled(Client *c, int px, int py)
{
	Node *n, *nx = NULL, *ny = NULL;
	int bestx = 1 << 30, besty = 1 << 30, d;

	focus(c);
	if (layout[curws] == LayoutTile || layout[curws] == LayoutDwindle) {
		dragmfact();
		return;
	}
	if (layout[curws] != LayoutBSP || !c->leaf)
		return;
	/* parmi les découpes qui contiennent la fenêtre, on prend la séparation
	 * verticale et la séparation horizontale les plus proches de la souris */
	for (n = c->leaf->parent; n; n = n->parent) {
		d = abs(divpos(n) - (n->vert ? px : py));
		if (n->vert && d < bestx) { bestx = d; nx = n; }
		if (!n->vert && d < besty) { besty = d; ny = n; }
	}
	if (nx || ny)
		dragsplits(nx, ny, px, py, nx && ny ? curresize : nx ? curhresize : curvresize);
}

/* Super + clic gauche sur une fenêtre en mosaïque : on la lâche sur une
 * autre fenêtre pour échanger leurs places */
static void
dragswap(Client *c)
{
	XEvent ev;
	Window dw, child;
	int di;
	unsigned int dui;
	Client *t;

	focus(c);
	if (XGrabPointer(dpy, root, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
	                 GrabModeAsync, GrabModeAsync, None, curmove, CurrentTime) != GrabSuccess)
		return;
	do {
		XMaskEvent(dpy, ButtonReleaseMask | PointerMotionMask | ExposureMask
		           | SubstructureRedirectMask, &ev);
		if (ev.type != ButtonRelease && ev.type != MotionNotify)
			handle(&ev);
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
	XQueryPointer(dpy, root, &dw, &child, &di, &di, &di, &di, &dui);
	if ((t = wintoclient(child)) && t != c && istiled(t) && istiled(c)) {
		swapclients(c, t);
		arrange();
	}
}

/* Clic sur le fond d'écran : si c'est dans un espace entre deux fenêtres,
 * on fait glisser la séparation */
static void
rootclick(XButtonEvent *ev)
{
	Node *n;

	if (ev->button != Button1)
		return;
	if (layout[curws] == LayoutBSP && (n = splitat(tree[curws], ev->x_root, ev->y_root)))
		dragsplits(n->vert ? n : NULL, n->vert ? NULL : n, ev->x_root, ev->y_root,
		           n->vert ? curhresize : curvresize);
	else if (layout[curws] == LayoutTile && tilediv >= 0
	&& ev->x_root >= tilediv && ev->x_root < tilediv + gappx && ev->y_root > bh)
		dragmfact();
}

/* Survol du fond : curseur « double flèche » au-dessus des séparations */
static void
rootmotion(XMotionEvent *ev)
{
	Node *n;
	Cursor c = cursor;

	if (ev->window != root || ev->subwindow != None)
		return;
	if (layout[curws] == LayoutBSP && (n = splitat(tree[curws], ev->x_root, ev->y_root)))
		c = n->vert ? curhresize : curvresize;
	else if (layout[curws] == LayoutTile && tilediv >= 0
	&& ev->x_root >= tilediv && ev->x_root < tilediv + gappx && ev->y_root > bh)
		c = curhresize;
	if (c != rootcur) {
		XDefineCursor(dpy, root, c);
		rootcur = c;
	}
}

static void
buttonpress(XEvent *e)
{
	XButtonEvent *ev = &e->xbutton;
	Client *c;

	if (ev->window == barwin) {
		barclick(ev);
		return;
	}
	if (ev->window == root) {
		rootclick(ev);
		return;
	}
	if (!(c = wintoclient(ev->window)))
		return;
	if (CLEANMASK(ev->state) == CLEANMASK(MODKEY | ShiftMask)
	&& (ev->button == Button1 || ev->button == Button3)) {
		/* Super + Maj + glisser : la fenêtre devient flottante */
		XAllowEvents(dpy, AsyncPointer, CurrentTime);
		mousedrag(c, ev->button);
	} else if (CLEANMASK(ev->state) == CLEANMASK(MODKEY)
	&& (ev->button == Button1 || ev->button == Button3)) {
		XAllowEvents(dpy, AsyncPointer, CurrentTime);
		if (c->floating)
			mousedrag(c, ev->button);       /* flottante : déplacer / redimensionner */
		else if (c->fullscreen)
			;
		else if (ev->button == Button1)
			dragswap(c);                    /* mosaïque : échanger de place */
		else
			resizetiled(c, ev->x_root, ev->y_root);
	} else {
		focus(c);
		restack();
		XAllowEvents(dpy, ReplayPointer, CurrentTime);  /* l'appli reçoit quand même le clic */
	}
}

static void
clientmessage(XEvent *e)
{
	XClientMessageEvent *ev = &e->xclient;
	Client *c = wintoclient(ev->window);

	if (!c)
		return;
	if (ev->message_type == netatom[NetWMState]) {
		/* data.l[0] : 0 = retirer, 1 = ajouter, 2 = basculer */
		if ((Atom)ev->data.l[1] == netatom[NetWMFullscreen]
		|| (Atom)ev->data.l[2] == netatom[NetWMFullscreen])
			setfullscreen(c, ev->data.l[0] == 1 || (ev->data.l[0] == 2 && !c->fullscreen));
	} else if (ev->message_type == netatom[NetActiveWindow]) {
		if (c->ws != curws) {
			Arg a = { .i = c->ws };
			view(&a);
		}
		focus(c);
		restack();
	}
}

static void
configurerequest(XEvent *e)
{
	XConfigureRequestEvent *ev = &e->xconfigurerequest;
	XWindowChanges wc;
	Client *c = wintoclient(ev->window);

	if (c) {
		if (c->floating && !c->fullscreen) {
			if (ev->value_mask & CWX)      c->fx = ev->x;
			if (ev->value_mask & CWY)      c->fy = ev->y;
			if (ev->value_mask & CWWidth)  c->fw = ev->width;
			if (ev->value_mask & CWHeight) c->fh = ev->height;
			if (c->ws == curws)
				resize(c, c->fx, c->fy, c->fw, c->fh);
		} else {
			configure(c);  /* en mosaïque, c'est nous qui décidons */
		}
	} else {
		wc.x = ev->x;
		wc.y = ev->y;
		wc.width = ev->width;
		wc.height = ev->height;
		wc.border_width = ev->border_width;
		wc.sibling = ev->above;
		wc.stack_mode = ev->detail;
		XConfigureWindow(dpy, ev->window, ev->value_mask, &wc);
	}
	XSync(dpy, False);
}

static void
rootconfigure(XEvent *e)
{
	XConfigureEvent *ev = &e->xconfigure;

	if (ev->window != root || (ev->width == sw && ev->height == sh))
		return;
	/* l'écran a changé de taille (xrandr) */
	sw = ev->width;
	sh = ev->height;
	XftDrawDestroy(bardraw);
	XFreePixmap(dpy, barpm);
	barpm = XCreatePixmap(dpy, root, sw, bh, DefaultDepth(dpy, screen));
	bardraw = XftDrawCreate(dpy, barpm, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen));
	XMoveResizeWindow(dpy, barwin, 0, 0, sw, bh);
	arrange();
}

static void
enternotify(XEvent *e)
{
	XCrossingEvent *ev = &e->xcrossing;
	Client *c;

	if ((ev->mode != NotifyNormal || ev->detail == NotifyInferior) && ev->window != root)
		return;
	/* le focus suit la souris */
	if ((c = wintoclient(ev->window)) && c->ws == curws && c != sel[curws])
		focus(c);
}

static void
grabkeys(void)
{
	unsigned int i, j, mods[4];
	XModifierKeymap *mm = XGetModifierMapping(dpy);
	KeyCode numlock = XKeysymToKeycode(dpy, XK_Num_Lock);

	numlockmask = 0;
	for (i = 0; i < 8; i++)
		for (j = 0; j < (unsigned int)mm->max_keypermod; j++)
			if (numlock && mm->modifiermap[i * mm->max_keypermod + j] == numlock)
				numlockmask = 1 << i;
	XFreeModifiermap(mm);

	/* on capture chaque raccourci avec et sans Verr. Num / Verr. Maj */
	mods[0] = 0; mods[1] = LockMask; mods[2] = numlockmask; mods[3] = numlockmask | LockMask;
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	for (i = 0; i < LENGTH(keys); i++) {
		if (!(keycodes[i] = XKeysymToKeycode(dpy, keys[i].sym)))
			continue;
		for (j = 0; j < 4; j++)
			XGrabKey(dpy, keycodes[i], keys[i].mod | mods[j], root, True,
			         GrabModeAsync, GrabModeAsync);
	}
}

static void
keypress(XEvent *e)
{
	unsigned int i;

	/* on compare la touche physique (keycode), pas le caractère :
	 * Super+& en AZERTY = Super+1 */
	for (i = 0; i < LENGTH(keys); i++)
		if (keycodes[i] == e->xkey.keycode
		&& CLEANMASK(keys[i].mod) == CLEANMASK(e->xkey.state)
		&& keys[i].func)
			keys[i].func(&keys[i].arg);
}

static void
maprequest(XEvent *e)
{
	XWindowAttributes wa;
	Window w = e->xmaprequest.window;

	if (!XGetWindowAttributes(dpy, w, &wa) || wa.override_redirect)
		return;
	if (!wintoclient(w))
		manage(w, &wa);
}

static void
propertynotify(XEvent *e)
{
	XPropertyEvent *ev = &e->xproperty;
	Client *c;

	if (ev->window == root && ev->atom == XA_WM_NAME) {
		updatestatus();
	} else if (ev->state != PropertyDelete && (c = wintoclient(ev->window))) {
		if (ev->atom == XA_WM_NAME || ev->atom == netatom[NetWMName]) {
			updatetitle(c);
			if (c == sel[curws])
				drawbar();
		}
	}
}

static void
unmapnotify(XEvent *e)
{
	Client *c = wintoclient(e->xunmap.window);

	if (!c)
		return;
	if (e->xunmap.send_event)
		setclientstate(c, WithdrawnState);
	else
		unmanage(c, 0);
}

static void
handle(XEvent *e)
{
	switch (e->type) {
	case ButtonPress:      buttonpress(e); break;
	case ClientMessage:    clientmessage(e); break;
	case ConfigureRequest: configurerequest(e); break;
	case ConfigureNotify:  rootconfigure(e); break;
	case DestroyNotify: {
		Client *c = wintoclient(e->xdestroywindow.window);
		if (c)
			unmanage(c, 1);
		break;
	}
	case EnterNotify:      enternotify(e); break;
	case Expose:
		if (e->xexpose.window == barwin && e->xexpose.count == 0)
			drawbar();
		break;
	case KeyPress:         keypress(e); break;
	case MotionNotify:     rootmotion(&e->xmotion); break;
	case MappingNotify:
		XRefreshKeyboardMapping(&e->xmapping);
		if (e->xmapping.request == MappingKeyboard)
			grabkeys();
		break;
	case MapRequest:       maprequest(e); break;
	case PropertyNotify:   propertynotify(e); break;
	case UnmapNotify:      unmapnotify(e); break;
	}
}

/* ------------------------------------------------------------------ */
/* Actions (raccourcis clavier)                                        */
/* ------------------------------------------------------------------ */

static void
spawn(const Arg *arg)
{
	char *const *argv = (char *const *)arg->v;
	struct sigaction sa;

	if (fork() == 0) {
		close(ConnectionNumber(dpy));
		setsid();
		sigemptyset(&sa.sa_mask);
		sa.sa_flags = 0;
		sa.sa_handler = SIG_DFL;
		sigaction(SIGCHLD, &sa, NULL);
		execvp(argv[0], argv);
		fprintf(stderr, "linwm : impossible de lancer %s\n", argv[0]);
		_exit(1);
	}
}

static void
killclient(const Arg *arg)
{
	Client *c = sel[curws];

	(void)arg;
	if (!c)
		return;
	if (!sendevent(c, wmatom[WMDelete])) {  /* l'appli ne sait pas se fermer : on force */
		XGrabServer(dpy);
		XSetCloseDownMode(dpy, DestroyAll);
		XKillClient(dpy, c->win);
		XSync(dpy, False);
		XUngrabServer(dpy);
	}
}

static void
focusstack(const Arg *arg)
{
	Client *c;

	if (!sel[curws] || !(c = neighbour(sel[curws], arg->i, 0)))
		return;
	focus(c);
	restack();
}

static void
movestack(const Arg *arg)
{
	Client *s = sel[curws], *c;

	if (!s || !istiled(s) || !(c = neighbour(s, arg->i, 1)) || c == s)
		return;
	swapclients(s, c);
	arrange();
}

static void
setmfact(const Arg *arg)
{
	float f = mfact[curws] + arg->f;
	Client *s = sel[curws];

	if (layout[curws] == LayoutBSP) {  /* agrandit / rétrécit la fenêtre active */
		Node *l, *p;
		if (!s || !(l = s->leaf) || !(p = l->parent))
			return;
		f = p->ratio + (p->a == l ? arg->f : -arg->f);
		if (f < 0.1 || f > 0.9)
			return;
		p->ratio = f;
		arrange();
		return;
	}
	if (f < 0.1 || f > 0.9)
		return;
	mfact[curws] = f;
	arrange();
}

/* Met la fenêtre active à la place principale (ou l'échange avec la suivante) */
static void
zoom(const Arg *arg)
{
	Client *s = sel[curws], *m;

	(void)arg;
	if (!s || !istiled(s))
		return;
	for (m = clients; m && !istiled(m); m = m->next);
	if (m == s) {
		if (!(m = neighbour(s, +1, 1)) || m == s)
			return;
		swapclients(s, m);
		focus(m);
	} else {
		swapclients(s, m);
	}
	arrange();
}

static void
togglemonocle(const Arg *arg)
{
	(void)arg;
	if (layout[curws] == LayoutMonocle) {
		layout[curws] = prevlayout[curws];
	} else {
		prevlayout[curws] = layout[curws];
		layout[curws] = LayoutMonocle;
	}
	arrange();
}

/* Retourne la découpe de la fenêtre active (côte à côte <-> haut/bas) */
static void
rotatesplit(const Arg *arg)
{
	Client *s = sel[curws];

	(void)arg;
	if (!s || !s->leaf || !s->leaf->parent)
		return;
	s->leaf->parent->vert = !s->leaf->parent->vert;
	arrange();
}

static void
cyclelayout(const Arg *arg)
{
	(void)arg;
	layout[curws] = (layout[curws] + 1) % LayoutLast;
	arrange();
}

static void
togglefloating(const Arg *arg)
{
	Client *c = sel[curws];

	(void)arg;
	if (!c || c->fullscreen)
		return;
	c->floating = !c->floating;
	if (c->floating) {
		c->fx = c->x; c->fy = c->y; c->fw = c->w; c->fh = c->h;
	}
	arrange();
}

static void
togglefullscreen(const Arg *arg)
{
	(void)arg;
	if (sel[curws])
		setfullscreen(sel[curws], !sel[curws]->fullscreen);
}

static void
view(const Arg *arg)
{
	if (arg->i == curws)
		return;
	curws = arg->i;
	arrange();
	focus(NULL);
}

static void
sendtows(const Arg *arg)
{
	Client *c = sel[curws];

	if (!c || arg->i == curws)
		return;
	treeremove(c);  /* arrange() la remettra dans l'arbre du nouveau bureau */
	c->ws = arg->i;
	sel[curws] = NULL;
	XSetWindowBorder(dpy, c->win, cbnormal.pixel);
	focus(NULL);
	arrange();
}

static void
quit(const Arg *arg)
{
	(void)arg;
	running = 0;
}

/* Relance linwm (nouvelle version incluse) sans fermer les fenêtres :
 * on quitte proprement, puis on se remplace par le programme linwm.
 * Les fenêtres ouvertes sont reprises par scan() au redémarrage. */
static void
restartwm(const Arg *arg)
{
	(void)arg;
	restart = 1;
	running = 0;
}

/* ------------------------------------------------------------------ */
/* Démarrage et arrêt                                                  */
/* ------------------------------------------------------------------ */

static void
alloccolor(const char *name, XftColor *col)
{
	if (!XftColorAllocName(dpy, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen), name, col)) {
		fprintf(stderr, "linwm : couleur invalide : %s\n", name);
		exit(1);
	}
}

static void
setup(void)
{
	XSetWindowAttributes wa;
	struct sigaction sa;
	int i;

	/* pas de processus zombies quand les applis lancées se terminent */
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_NOCLDSTOP | SA_NOCLDWAIT | SA_RESTART;
	sa.sa_handler = SIG_IGN;
	sigaction(SIGCHLD, &sa, NULL);
	while (waitpid(-1, NULL, WNOHANG) > 0);

	screen = DefaultScreen(dpy);
	root = RootWindow(dpy, screen);
	sw = DisplayWidth(dpy, screen);
	sh = DisplayHeight(dpy, screen);
	for (i = 0; i < NUM_WS; i++)
		mfact[i] = mfact_def;

	if (!(xfont = XftFontOpenName(dpy, screen, fontname))
	&& !(xfont = XftFontOpenName(dpy, screen, "monospace:size=10")))
		die("impossible de charger une police");
	bh = xfont->ascent + xfont->descent + 8;

	alloccolor(col_bg, &cbg);
	alloccolor(col_fg, &cfg);
	alloccolor(col_selbg, &cselbg);
	alloccolor(col_selfg, &cselfg);
	alloccolor(col_bfocus, &cbfocus);
	alloccolor(col_bnormal, &cbnormal);
	gc = XCreateGC(dpy, root, 0, NULL);
	cursor = XCreateFontCursor(dpy, XC_left_ptr);
	curmove = XCreateFontCursor(dpy, XC_fleur);
	curhresize = XCreateFontCursor(dpy, XC_sb_h_double_arrow);
	curvresize = XCreateFontCursor(dpy, XC_sb_v_double_arrow);
	curresize = XCreateFontCursor(dpy, XC_bottom_right_corner);
	rootcur = cursor;

	utf8string = XInternAtom(dpy, "UTF8_STRING", False);
	wmatom[WMProtocols] = XInternAtom(dpy, "WM_PROTOCOLS", False);
	wmatom[WMDelete] = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
	wmatom[WMState] = XInternAtom(dpy, "WM_STATE", False);
	wmatom[WMTakeFocus] = XInternAtom(dpy, "WM_TAKE_FOCUS", False);
	netatom[NetSupported] = XInternAtom(dpy, "_NET_SUPPORTED", False);
	netatom[NetWMName] = XInternAtom(dpy, "_NET_WM_NAME", False);
	netatom[NetWMState] = XInternAtom(dpy, "_NET_WM_STATE", False);
	netatom[NetWMFullscreen] = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
	netatom[NetActiveWindow] = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
	netatom[NetWMWindowType] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
	netatom[NetWMWindowTypeDialog] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
	netatom[NetWMCheck] = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
	netatom[NetClientList] = XInternAtom(dpy, "_NET_CLIENT_LIST", False);

	/* annonce aux applis qu'un gestionnaire compatible EWMH tourne */
	wmcheckwin = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
	XChangeProperty(dpy, wmcheckwin, netatom[NetWMCheck], XA_WINDOW, 32,
	                PropModeReplace, (unsigned char *)&wmcheckwin, 1);
	XChangeProperty(dpy, wmcheckwin, netatom[NetWMName], utf8string, 8,
	                PropModeReplace, (unsigned char *)"linwm", 5);
	XChangeProperty(dpy, root, netatom[NetWMCheck], XA_WINDOW, 32,
	                PropModeReplace, (unsigned char *)&wmcheckwin, 1);
	XChangeProperty(dpy, root, netatom[NetSupported], XA_ATOM, 32,
	                PropModeReplace, (unsigned char *)netatom, NetLast);
	XDeleteProperty(dpy, root, netatom[NetClientList]);

	createbar();
	updatestatus();

	wa.cursor = cursor;
	wa.event_mask = ButtonPressMask | PointerMotionMask  /* clics et survol des espaces */
	              | SubstructureRedirectMask | SubstructureNotifyMask | StructureNotifyMask
	              | PropertyChangeMask | EnterWindowMask;
	XChangeWindowAttributes(dpy, root, CWEventMask | CWCursor, &wa);
	grabkeys();
	focus(NULL);
}

/* Prend en charge les fenêtres déjà ouvertes au démarrage */
static void
scan(void)
{
	Window d1, d2, *wins = NULL;
	unsigned int i, num;
	XWindowAttributes wa;

	if (!XQueryTree(dpy, root, &d1, &d2, &wins, &num))
		return;
	for (i = 0; i < num; i++) {
		if (!XGetWindowAttributes(dpy, wins[i], &wa) || wa.override_redirect)
			continue;
		if (wa.map_state == IsViewable)
			manage(wins[i], &wa);
	}
	if (wins)
		XFree(wins);
}

static void
cleanup(void)
{
	Client *c, *next;

	/* ramène toutes les fenêtres à l'écran pour ne rien perdre */
	for (c = clients; c; c = next) {
		next = c->next;
		XMoveWindow(dpy, c->win, gappx, bh + gappx);
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		treeremove(c);
		free(c);
	}
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	XftDrawDestroy(bardraw);
	XFreePixmap(dpy, barpm);
	XDestroyWindow(dpy, barwin);
	XDestroyWindow(dpy, wmcheckwin);
	XFreeGC(dpy, gc);
	XFreeCursor(dpy, cursor);
	XFreeCursor(dpy, curmove);
	XFreeCursor(dpy, curhresize);
	XFreeCursor(dpy, curvresize);
	XFreeCursor(dpy, curresize);
	XftFontClose(dpy, xfont);
	XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
	XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	XSync(dpy, False);
}

int
main(int argc, char *argv[])
{
	XEvent ev;

	if (argc == 2 && !strcmp(argv[1], "-v")) {
		puts("linwm " VERSION);
		return 0;
	}
	if (argc != 1)
		die("usage : linwm [-v]");
	setlocale(LC_CTYPE, "");
	if (!(dpy = XOpenDisplay(NULL)))
		die("impossible de se connecter au serveur X (DISPLAY)");

	/* Un seul gestionnaire de fenêtres à la fois : si un autre a déjà
	 * demandé SubstructureRedirect, le serveur X nous renvoie une erreur. */
	XSetErrorHandler(xerrorstart);
	XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask);
	XSync(dpy, False);
	XSetErrorHandler(xerror);

	setup();
	scan();
	XSync(dpy, False);
	while (running && !XNextEvent(dpy, &ev))
		handle(&ev);
	cleanup();
	XCloseDisplay(dpy);
	if (restart) {
		execvp(argv[0], argv);
		die("impossible de se relancer");
	}
	return 0;
}
