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
 *
 * Plusieurs écrans : chaque écran affiche un des 9 bureaux et a sa propre
 * barre. Quand on branche / débranche un écran (ou que la fenêtre de la VM
 * change de taille), l'extension RandR nous prévient : on lance
 * « linlux-ecrans » qui allume les écrans, puis on recalcule tout.
 */
#include <X11/Xatom.h>
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xft/Xft.h>
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#include <X11/XKBlib.h>
#include <X11/XF86keysym.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xinerama.h>
#include <X11/extensions/Xrandr.h>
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
#define MAXMON    8   /* nombre maximum d'écrans */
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
	int sticky;          /* visible sur tous les bureaux (vidéo PiP, Super+S) */
	Node *leaf;          /* place dans l'arbre de découpe */
	Client *next;
};

/* Un écran physique */
typedef struct {
	int x, y, w, h;   /* position et taille de l'écran           */
	int ws;           /* bureau affiché sur cet écran            */
	Window barwin;    /* sa barre                                */
	int tilediv;      /* x de la séparation en principale + pile */
} Monitor;

enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMLast };
enum { LayoutBSP, LayoutDwindle, LayoutTile, LayoutMonocle, LayoutLast };  /* dispositions */
enum { NetSupported, NetWMName, NetWMState, NetWMFullscreen, NetActiveWindow,
       NetWMWindowType, NetWMWindowTypeDialog, NetWMCheck, NetClientList,
       NetWMSticky, NetWMAbove, NetWMMoveResize, NetLast };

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
static void snapdir(const Arg *arg);
static void togglefullscreen(const Arg *arg);
static void togglesticky(const Arg *arg);
static void view(const Arg *arg);
static void sendtows(const Arg *arg);
static void focusmon(const Arg *arg);
static void sendtomon(const Arg *arg);
static void quit(const Arg *arg);
static void restartwm(const Arg *arg);

/* Fonctions internes */
static void arrange(void);
static void drawbars(void);
static void focus(Client *c);
static void handle(XEvent *e);
static void restack(void);

#include "config.h"

static Display *dpy;
static Window root, wmcheckwin;
static int screen, sw, sh, bh;  /* sw, sh : taille totale (tous les écrans) */
static int running = 1;
static int restart = 0;  /* relancer linwm au lieu de quitter */
static Monitor mons[MAXMON];
static int nmons = 0;
static int selmon = 0;          /* écran actif (celui du focus) */
#define CURWS (mons[selmon].ws) /* bureau de l'écran actif      */
static int rrevbase = -1;       /* événements RandR (-1 = extension absente) */
static float mfact[NUM_WS];
static int layout[NUM_WS];      /* disposition de chaque bureau */
static int prevlayout[NUM_WS];  /* pour revenir du mode monocle  */
static Client *clients = NULL;
static Client *sel[NUM_WS];     /* dernière fenêtre active de chaque bureau */
static Client *focused = NULL;  /* la fenêtre qui a le clavier */
static Node *tree[NUM_WS];      /* arbre de découpe de chaque bureau */
static unsigned int numlockmask = 0;
static KeyCode keycodes[LENGTH(keys)];
static KeyCode tapcodes[LENGTH(tapkeys)];  /* touches du double appui (Super) */
static int tapdown = 0;         /* Super est enfoncée                         */
static int tapother = 0;        /* … et on a fait autre chose en même temps   */
static Time taptime = 0;        /* moment de l'appui sur Super                */
static Time lasttap = 0;        /* moment du dernier appui court sur Super    */
static XftFont *xfont;
static XftColor cbg, cfg, cselbg, cselfg, cbfocus, cbnormal;
static Pixmap barpm;
static XftDraw *bardraw;
static GC gc;
static Cursor cursor, curmove, curhresize, curvresize, curresize;
static Cursor rootcur;          /* curseur actuellement affiché sur le fond */
static Time lastmotion = 0;     /* pour limiter le rafraîchissement pendant un glisser */
static char status[256] = "linwm " VERSION;
static Atom wmatom[WMLast], netatom[NetLast], utf8string, wmrole;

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

/* Écran qui affiche le bureau ws (-1 = bureau caché) */
static int
wsmon(int ws)
{
	int i;

	for (i = 0; i < nmons; i++)
		if (mons[i].ws == ws)
			return i;
	return -1;
}

/* Écran qui contient le point (x, y) (le plus proche s'il est entre deux) */
static int
montopoint(int x, int y)
{
	int i, best = 0, bestd = 1 << 30;

	for (i = 0; i < nmons; i++) {
		Monitor *m = &mons[i];
		int dx = x < m->x ? m->x - x : x >= m->x + m->w ? x - m->x - m->w + 1 : 0;
		int dy = y < m->y ? m->y - y : y >= m->y + m->h ? y - m->y - m->h + 1 : 0;
		if (dx + dy < bestd) {
			bestd = dx + dy;
			best = i;
		}
	}
	return best;
}

/* Fenêtre en mosaïque sur le bureau ws */
static int
tiledon(Client *c, int ws)
{
	return c->ws == ws && !c->floating && !c->fullscreen;
}

/* … sur le bureau de l'écran actif */
static int
istiled(Client *c)
{
	return tiledon(c, CURWS);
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

/* Fenêtre « vidéo dans une vidéo » (Picture-in-Picture) de Firefox ou Chromium ? */
static int
ispip(Client *c)
{
	static const char *titres[] = { "picture-in-picture", "picture in picture",
	                                "incrustation vidéo", "incrustation video" };
	char role[64], low[256];
	unsigned int i;

	if (gettextprop(c->win, wmrole, role, sizeof role)
	&& (!strcmp(role, "PictureInPicture") || !strcmp(role, "pictureinpicture")))
		return 1;
	for (i = 0; c->name[i] && i < sizeof low - 1; i++)
		low[i] = (c->name[i] >= 'A' && c->name[i] <= 'Z') ? c->name[i] + 32 : c->name[i];
	low[i] = '\0';
	for (i = 0; i < LENGTH(titres); i++)
		if (strstr(low, titres[i]))
			return 1;
	return 0;
}

/* Annonce à l'appli son état (épinglée / au premier plan / plein écran) */
static void
updatenetstate(Client *c)
{
	Atom st[3];
	int n = 0;

	if (c->fullscreen) st[n++] = netatom[NetWMFullscreen];
	if (c->sticky)     st[n++] = netatom[NetWMSticky];
	if (c->sticky)     st[n++] = netatom[NetWMAbove];
	XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
	                PropModeReplace, (unsigned char *)st, n);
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
	drawbars();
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

#define OK(x) ((x)->ws == CURWS && (!tiledonly || istiled(x)))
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
bsp(Monitor *m, int n, int x, int y, int w, int h)
{
	(void)n;
	if (tree[m->ws])
		bspnode(tree[m->ws], x, y, w, h);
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
dwindle(Monitor *m, int n, int x, int y, int w, int h)
{
	Client *c;
	int i = 0, bw2 = 2 * borderpx;

	for (c = clients; c; c = c->next) {
		if (!tiledon(c, m->ws))
			continue;
		if (i < n - 1) {
			float r = i == 0 ? mfact[m->ws] : 0.5;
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
tile(Monitor *m, int n, int x, int y, int w, int h)
{
	Client *c;
	int i = 0, bw2 = 2 * borderpx, sy = y;
	int mw = n > 1 ? (int)((w - gappx) * mfact[m->ws]) : w;

	m->tilediv = n > 1 ? x + mw : -1;
	for (c = clients; c; c = c->next) {
		if (!tiledon(c, m->ws))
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
monocle(Monitor *m, int n, int x, int y, int w, int h)
{
	Client *c;

	(void)n;
	for (c = clients; c; c = c->next)
		if (tiledon(c, m->ws))
			resize(c, x, y, w - 2 * borderpx, h - 2 * borderpx);
}

/* Le cœur du gestionnaire : place les fenêtres de tous les bureaux visibles */
static void
arrange(void)
{
	static void (*layouts[])(Monitor *, int, int, int, int, int) = { bsp, dwindle, tile, monocle };
	Client *c;
	Monitor *m;
	int i, n;

	/* les fenêtres épinglées passent sur le bureau affiché par leur écran */
	for (c = clients; c; c = c->next) {
		if (!c->sticky)
			continue;
		i = montopoint(c->fx + c->fw / 2, c->fy + c->fh / 2);
		if (c->ws != mons[i].ws) {
			if (sel[c->ws] == c)
				sel[c->ws] = NULL;
			c->ws = mons[i].ws;
		}
	}
	/* l'arbre contient toutes les fenêtres non flottantes */
	for (c = clients; c; c = c->next) {
		if (!c->floating && !c->leaf)
			treeinsert(c);
		else if (c->floating && c->leaf)
			treeremove(c);
	}
	for (c = clients; c; c = c->next) {
		if ((i = wsmon(c->ws)) < 0) {  /* bureau caché : on la pousse hors de l'écran */
			XMoveWindow(dpy, c->win, -(sw + c->w + 4 * borderpx), c->y);
			continue;
		}
		m = &mons[i];
		if (c->fullscreen) {
			resize(c, m->x, m->y, m->w, m->h);
		} else if (c->floating) {
			/* le bureau a changé d'écran (ou l'écran a disparu) :
			 * on recentre la fenêtre sur son écran */
			int cx = c->fx + c->fw / 2, cy = c->fy + c->fh / 2;
			if (cx < m->x || cx >= m->x + m->w || cy < m->y || cy >= m->y + m->h) {
				c->fx = m->x + (m->w - c->fw) / 2 - borderpx;
				c->fy = MAX(m->y + bh, m->y + bh + (m->h - bh - c->fh) / 2 - borderpx);
			}
			resize(c, c->fx, c->fy, c->fw, c->fh);
		}
	}
	for (i = 0; i < nmons; i++) {
		m = &mons[i];
		m->tilediv = -1;
		for (n = 0, c = clients; c; c = c->next)
			n += tiledon(c, m->ws);
		if (n > 0)
			layouts[layout[m->ws]](m, n, m->x + gappx, m->y + bh + gappx,
			                       m->w - 2 * gappx, m->h - bh - 2 * gappx);
	}
	restack();
}

/* Ordre d'empilement : flottantes au-dessus, plein écran tout en haut */
static void
restack(void)
{
	Client *c, *s;
	XEvent ev;
	int i;

	for (i = 0; i < nmons; i++) {
		int ws = mons[i].ws;
		s = sel[ws];
		if (s && layout[ws] == LayoutMonocle && !s->floating)
			XRaiseWindow(dpy, s->win);
		for (c = clients; c; c = c->next)
			if (c->ws == ws && c->floating)
				XRaiseWindow(dpy, c->win);
		if (s && s->floating)
			XRaiseWindow(dpy, s->win);
		for (c = clients; c; c = c->next)
			if (c->ws == ws && c->fullscreen)
				XRaiseWindow(dpy, c->win);
	}
	/* les vidéos PiP / fenêtres épinglées restent au-dessus de tout */
	for (c = clients; c; c = c->next)
		if (c->sticky)
			XRaiseWindow(dpy, c->win);
	XSync(dpy, False);
	/* les fenêtres ont bougé sous la souris : on ignore ces « entrées »
	 * pour que le focus ne saute pas tout seul */
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
	drawbars();
}

/* Donne le clavier à c. Si c est sur un autre écran, cet écran devient
 * l'écran actif. c == NULL : la dernière fenêtre active de l'écran actif. */
static void
focus(Client *c)
{
	int m;

	if (c && (m = wsmon(c->ws)) >= 0) {
		selmon = m;
	} else {
		c = sel[CURWS];
		if (!c || c->ws != CURWS)  /* de préférence pas la vidéo épinglée */
			for (c = clients; c && (c->ws != CURWS || c->sticky); c = c->next);
	}
	if (focused && focused != c)
		XSetWindowBorder(dpy, focused->win, cbnormal.pixel);
	focused = c;
	sel[CURWS] = c;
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
	drawbars();
}

/* Met la souris sur la fenêtre active de l'écran m (ou au milieu de l'écran) */
static void
warpto(int m)
{
	XEvent ev;
	Client *c = focused;
	int x = mons[m].x + mons[m].w / 2, y = mons[m].y + mons[m].h / 2;

	if (c && wsmon(c->ws) == m) {
		x = c->x + c->w / 2;
		y = c->y + c->h / 2;
	}
	XWarpPointer(dpy, None, root, 0, 0, 0, 0, x, y);
	XSync(dpy, False);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
}

static void
setfullscreen(Client *c, int fs)
{
	if (fs == c->fullscreen)
		return;
	c->fullscreen = fs;
	updatenetstate(c);
	arrange();
}

/* ------------------------------------------------------------------ */
/* Gestion des fenêtres                                                */
/* ------------------------------------------------------------------ */

/* Épingle c : elle flotte, reste au-dessus et suit l'écran sur tous les bureaux.
 * coin = 1 : on la range dans le coin en bas à droite (vidéo PiP qui s'ouvre). */
static void
setsticky(Client *c, int on, int coin)
{
	Monitor *m;
	int mi, maxw;

	if (on && !c->floating) {
		c->floating = 1;
		c->fx = c->x; c->fy = c->y; c->fw = c->w; c->fh = c->h;
	}
	c->sticky = on;
	if (on && coin) {
		m = &mons[(mi = wsmon(c->ws)) >= 0 ? mi : selmon];
		maxw = m->w * 2 / 5;          /* pas plus de 40 % de la largeur */
		if (c->fw > maxw && c->fw > 0) {
			c->fh = c->fh * maxw / c->fw;
			c->fw = maxw;
		}
		c->fx = m->x + m->w - c->fw - 2 * borderpx - 2 * gappx;
		c->fy = m->y + m->h - c->fh - 2 * borderpx - 2 * gappx;
	}
	updatenetstate(c);
}

static void
manage(Window w, XWindowAttributes *wa)
{
	Client *c, **tail, *parent;
	Window trans = None;
	XSizeHints hints;
	long supplied;
	int fixed = 0, mi;
	Monitor *m;

	if (!(c = calloc(1, sizeof *c)))
		die("plus de mémoire");
	c->win = w;
	c->ws = CURWS;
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
		/* centrée sur l'écran qui l'affiche */
		m = &mons[(mi = wsmon(c->ws)) >= 0 ? mi : selmon];
		c->fx = m->x + (m->w - c->fw) / 2 - borderpx;
		c->fy = MAX(m->y + bh, m->y + bh + (m->h - bh - c->fh) / 2 - borderpx);
	}

	if (ispip(c))  /* vidéo PiP : en bas à droite, sur tous les bureaux */
		setsticky(c, 1, 1);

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
	if (focused == c)
		focused = NULL;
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
	/* lâchée sur un autre écran : elle passe sur le bureau de cet écran */
	{
		int m = montopoint(c->fx + c->fw / 2, c->fy + c->fh / 2);
		if (mons[m].ws != c->ws) {
			if (sel[c->ws] == c)
				sel[c->ws] = NULL;
			c->ws = mons[m].ws;
			focus(c);
			arrange();
		}
	}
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

/* Largeur du bouton du menu rapide, tout à droite de la barre */
static int
menubtnw(void)
{
	return bh + barpad;
}

/* Largeur de la zone cliquable « menu rapide » (texte d'état + bouton) */
static int
statuszonew(void)
{
	return textw(status, strlen(status)) + 2 * barpad + menubtnw();
}

/* Dessine la barre de l'écran m (dans barpm, puis copiée dans sa fenêtre) */
static void
drawbar(Monitor *m)
{
	Client *c, *s = sel[m->ws];
	char label[4];
	int i, x = 0, w, stw, act = m == &mons[selmon];
	int dot = MAX(4, bh / 6);  /* petit carré « bureau occupé » */
	static const char *symbols[] = { "[+]", "[@]", "[]=", "[M]" };
	const char *lsym = symbols[layout[m->ws]];

	if (s && s->ws != m->ws)
		s = NULL;
	/* 1. Les bureaux : celui de l'écran en surbrillance (plus foncée si
	 *    l'écran n'est pas l'écran actif), souligné s'il est affiché sur un
	 *    autre écran, petit carré s'il contient des fenêtres */
	for (i = 0; i < NUM_WS; i++) {
		int occupied = 0, mine = i == m->ws;
		XftColor *fg = mine ? &cselfg : &cfg;
		for (c = clients; c; c = c->next)
			if (c->ws == i)
				occupied = 1;
		snprintf(label, sizeof label, "%d", i + 1);
		w = wslabelw(i);
		drawtext(x, w, label, fg, mine ? (act ? &cselbg : &cbnormal) : &cbg);
		XSetForeground(dpy, gc, fg->pixel);
		if (occupied)
			XFillRectangle(dpy, barpm, gc, x + dot / 2 + 1, dot / 2 + 1, dot, dot);
		if (!mine && wsmon(i) >= 0)
			XFillRectangle(dpy, barpm, gc, x + barpad / 2, bh - 2 - dot / 4,
			               w - barpad, MAX(2, dot / 3));
		x += w;
	}
	/* 2. La disposition */
	w = textw(lsym, strlen(lsym)) + 2 * barpad;
	drawtext(x, w, lsym, &cfg, &cbg);
	x += w;
	/* 3. Tout à droite : le bouton du menu rapide (petit triangle), puis à
	 *    sa gauche le texte d'état (défini par « xsetroot -name »). Un clic
	 *    sur l'un ou l'autre ouvre le menu rapide (voir barclick). */
	{
		int iw = menubtnw(), cx = m->w - iw / 2, cy = bh / 2, t = MAX(3, bh / 6);
		XPoint tri[3] = { { cx - t, cy - t / 2 }, { cx + t, cy - t / 2 }, { cx, cy + t / 2 + 1 } };
		drawtext(m->w - iw, iw, "", &cfg, &cbg);
		XSetForeground(dpy, gc, cfg.pixel);
		XFillPolygon(dpy, barpm, gc, tri, 3, Convex, CoordModeOrigin);
		stw = textw(status, strlen(status)) + 2 * barpad;
		if (stw > m->w - iw - x)
			stw = m->w - iw - x;
		drawtext(m->w - iw - stw, stw, status, &cfg, &cbg);
		stw += iw;
	}
	/* 4. Le titre de la fenêtre active au milieu */
	if (m->w - stw - x > 0)
		drawtext(x, m->w - stw - x, s ? s->name : "", s && act ? &cselfg : &cfg, &cbg);

	XCopyArea(dpy, barpm, m->barwin, gc, 0, 0, m->w, bh, 0, 0);
}

static void
drawbars(void)
{
	int i;

	for (i = 0; i < nmons; i++)
		drawbar(&mons[i]);
}

static int
bartomon(Window w)
{
	int i;

	for (i = 0; i < nmons; i++)
		if (mons[i].barwin == w)
			return i;
	return -1;
}

static void
barclick(XButtonEvent *ev, int m)
{
	int i, x = 0;

	if (m != selmon) {  /* clic sur la barre d'un autre écran : il devient actif */
		selmon = m;
		focus(NULL);
	}
	for (i = 0; i < NUM_WS; i++) {
		x += wslabelw(i);
		if (ev->x < x) {
			Arg a = { .i = i };
			view(&a);
			return;
		}
	}
	/* en haut à droite (heure, triangle) : menu rapide, comme sur GNOME */
	if (ev->x >= mons[m].w - statuszonew()) {
		Arg a = { .v = menurapidecmd };
		spawn(&a);
	}
}

static Window
createbar(Monitor *m)
{
	XSetWindowAttributes wa;
	Window w;

	wa.override_redirect = True;
	wa.background_pixel = cbg.pixel;
	wa.event_mask = ButtonPressMask | ExposureMask;
	w = XCreateWindow(dpy, root, m->x, m->y, m->w, bh, 0, DefaultDepth(dpy, screen),
	                  CopyFromParent, DefaultVisual(dpy, screen),
	                  CWOverrideRedirect | CWBackPixel | CWEventMask, &wa);
	XDefineCursor(dpy, w, cursor);
	XMapRaised(dpy, w);
	return w;
}

/* Deux écrans en miroir ont la même géométrie : on n'en garde qu'un */
static int
uniquegeom(Monitor *list, int n, XineramaScreenInfo *info)
{
	while (n--)
		if (list[n].x == info->x_org && list[n].y == info->y_org
		&& list[n].w == info->width && list[n].h == info->height)
			return 0;
	return 1;
}

/* (Re)lit la liste des écrans. Chaque écran garde son bureau ; un nouvel
 * écran reçoit le premier bureau libre. Renvoie 1 si quelque chose a changé. */
static int
updatemonitors(void)
{
	Monitor nm[MAXMON];
	XineramaScreenInfo *info = NULL;
	int i, j, n = 0, ninfo = 0, changed;

	memset(nm, 0, sizeof nm);
	if (XineramaIsActive(dpy) && (info = XineramaQueryScreens(dpy, &ninfo))) {
		for (i = 0; i < ninfo && n < MAXMON; i++)
			if (uniquegeom(nm, n, &info[i])) {
				nm[n].x = info[i].x_org;
				nm[n].y = info[i].y_org;
				nm[n].w = info[i].width;
				nm[n].h = info[i].height;
				n++;
			}
		XFree(info);
	}
	if (n == 0) {  /* pas de Xinerama : un seul grand écran */
		nm[0].w = sw;
		nm[0].h = sh;
		n = 1;
	}
	/* de gauche à droite, puis de haut en bas (pour Super+O) */
	for (i = 1; i < n; i++)
		for (j = i; j > 0 && (nm[j].x < nm[j - 1].x
		     || (nm[j].x == nm[j - 1].x && nm[j].y < nm[j - 1].y)); j--) {
			Monitor t = nm[j]; nm[j] = nm[j - 1]; nm[j - 1] = t;
		}

	changed = n != nmons;
	for (i = 0; i < n; i++) {
		if (i < nmons) {
			changed |= nm[i].x != mons[i].x || nm[i].y != mons[i].y
			        || nm[i].w != mons[i].w || nm[i].h != mons[i].h;
			nm[i].ws = mons[i].ws;
			nm[i].barwin = mons[i].barwin;
		} else {
			for (nm[i].ws = 0; nm[i].ws < NUM_WS; nm[i].ws++) {
				for (j = 0; j < i && nm[j].ws != nm[i].ws; j++);
				if (j == i)
					break;
			}
			nm[i].barwin = None;
		}
		nm[i].tilediv = -1;
	}
	if (!changed)
		return 0;
	for (i = n; i < nmons; i++)  /* écrans débranchés */
		XDestroyWindow(dpy, mons[i].barwin);
	memcpy(mons, nm, sizeof mons);
	nmons = n;
	if (selmon >= nmons)
		selmon = 0;
	for (i = 0; i < nmons; i++) {
		if (mons[i].barwin == None)
			mons[i].barwin = createbar(&mons[i]);
		else
			XMoveResizeWindow(dpy, mons[i].barwin, mons[i].x, mons[i].y, mons[i].w, bh);
	}
	/* une seule image de barre, assez large pour le plus grand écran
	 * (largeur prise sur les écrans eux-mêmes : sw peut encore être
	 * l'ancienne taille quand l'écran vient de grandir) */
	for (i = 0, j = sw; i < nmons; i++)
		j = MAX(j, mons[i].w);
	if (bardraw)
		XftDrawDestroy(bardraw);
	if (barpm)
		XFreePixmap(dpy, barpm);
	barpm = XCreatePixmap(dpy, root, j, bh, DefaultDepth(dpy, screen));
	bardraw = XftDrawCreate(dpy, barpm, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen));
	return 1;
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
dragmfact(Monitor *m)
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
			f = (float)(ev.xmotion.x_root - m->x - gappx) / (m->w - 3 * gappx);
			mfact[m->ws] = f < 0.1 ? 0.1 : f > 0.9 ? 0.9 : f;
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
	if (layout[CURWS] == LayoutTile || layout[CURWS] == LayoutDwindle) {
		dragmfact(&mons[selmon]);
		return;
	}
	if (layout[CURWS] != LayoutBSP || !c->leaf)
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
 * autre fenêtre pour échanger leurs places (même sur un autre écran),
 * ou sur un écran vide pour l'y envoyer */
static void
dragswap(Client *c)
{
	XEvent ev;
	Window dw, child;
	int di, px, py, m;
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
	XQueryPointer(dpy, root, &dw, &child, &px, &py, &di, &di, &dui);
	if (!istiled(c))
		return;
	if ((t = wintoclient(child)) && t != c && tiledon(t, t->ws)) {
		/* les deux fenêtres échangent aussi leur bureau (autre écran) */
		int ws = c->ws;
		c->ws = t->ws;
		t->ws = ws;
		if (sel[t->ws] == c)
			sel[t->ws] = t;
		swapclients(c, t);
		focus(c);
		arrange();
	} else if (!t && (m = montopoint(px, py)) != selmon) {
		/* lâchée sur un autre écran, hors des fenêtres : elle y part */
		treeremove(c);
		if (sel[c->ws] == c)
			sel[c->ws] = NULL;
		c->ws = mons[m].ws;
		focus(c);
		arrange();
	}
}

/* La séparation « principale + pile » de l'écran m est-elle sous (x, y) ? */
static int
ontilediv(Monitor *m, int x, int y)
{
	return layout[m->ws] == LayoutTile && m->tilediv >= 0
	    && x >= m->tilediv && x < m->tilediv + gappx && y > m->y + bh;
}

/* Clic sur le fond d'écran : si c'est dans un espace entre deux fenêtres,
 * on fait glisser la séparation */
static void
rootclick(XButtonEvent *ev)
{
	Node *n;
	Monitor *m = &mons[montopoint(ev->x_root, ev->y_root)];

	if (ev->button != Button1)
		return;
	if (m != &mons[selmon]) {
		selmon = m - mons;
		focus(NULL);
	}
	if (layout[m->ws] == LayoutBSP && (n = splitat(tree[m->ws], ev->x_root, ev->y_root)))
		dragsplits(n->vert ? n : NULL, n->vert ? NULL : n, ev->x_root, ev->y_root,
		           n->vert ? curhresize : curvresize);
	else if (ontilediv(m, ev->x_root, ev->y_root))
		dragmfact(m);
}

/* Survol du fond : curseur « double flèche » au-dessus des séparations.
 * Passer la souris sur un autre écran en fait l'écran actif. */
static void
rootmotion(XMotionEvent *ev)
{
	Node *n;
	Cursor c = cursor;
	Monitor *m;
	int mi;

	if (ev->window != root)
		return;
	if ((mi = montopoint(ev->x_root, ev->y_root)) != selmon && ev->subwindow == None) {
		selmon = mi;
		focus(NULL);
	}
	if (ev->subwindow != None)
		return;
	m = &mons[mi];
	if (layout[m->ws] == LayoutBSP && (n = splitat(tree[m->ws], ev->x_root, ev->y_root)))
		c = n->vert ? curhresize : curvresize;
	else if (ontilediv(m, ev->x_root, ev->y_root))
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
	int m;

	tapother = 1;  /* Super + clic : pas un double appui */
	lasttap = 0;

	if ((m = bartomon(ev->window)) >= 0) {
		barclick(ev, m);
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
		/* « toujours visible » / « au premier plan » (ex. vidéo PiP) : on épingle */
		if ((Atom)ev->data.l[1] == netatom[NetWMSticky] || (Atom)ev->data.l[2] == netatom[NetWMSticky]
		|| (Atom)ev->data.l[1] == netatom[NetWMAbove] || (Atom)ev->data.l[2] == netatom[NetWMAbove]) {
			int on = ev->data.l[0] == 1 || (ev->data.l[0] == 2 && !c->sticky);
			if (on != c->sticky) {
				setsticky(c, on, 0);
				arrange();
			}
		}
	} else if (ev->message_type == netatom[NetWMMoveResize]) {
		/* l'appli demande à être déplacée à la souris (ex. on attrape la vidéo PiP
		 * n'importe où pour la bouger) : 8 = déplacer, 0 à 7 = bords, 11 = annuler */
		Window dw;
		int di;
		unsigned int mask;
		long dir = ev->data.l[2];

		XQueryPointer(dpy, root, &dw, &dw, &di, &di, &di, &di, &mask);
		if (!(mask & (Button1Mask | Button2Mask | Button3Mask)) || dir > 8)
			return;  /* bouton déjà relâché, ou déplacement au clavier */
		if (dir != 8 && !c->floating)
			return;  /* en mosaïque, la taille se règle avec Super + clic droit */
		mousedrag(c, dir == 8 ? Button1 : Button3);
	} else if (ev->message_type == netatom[NetActiveWindow]) {
		if (wsmon(c->ws) < 0) {  /* bureau caché : on l'affiche */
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
			if (wsmon(c->ws) >= 0)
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

/* La taille de l'écran a changé : le fond a été posé à l'ancienne taille
 * (il se répéterait en mosaïque), on le refait */
static void
refairefond(void)
{
	static const char *fondcmd[] = { "linlux-fond", NULL };
	Arg a = { .v = fondcmd };

	spawn(&a);
}

/* Les écrans ont peut-être changé : on relit leur liste et on replace tout */
static void
screenschanged(void)
{
	int ow = sw, oh = sh;

	sw = DisplayWidth(dpy, screen);
	sh = DisplayHeight(dpy, screen);
	if (sw != ow || sh != oh)
		refairefond();
	if (updatemonitors()) {
		arrange();
		focus(NULL);
	}
}

static void
rootconfigure(XEvent *e)
{
	XConfigureEvent *ev = &e->xconfigure;

	if (ev->window != root || (ev->width == sw && ev->height == sh))
		return;
	/* met à jour la taille d'écran connue de Xlib (DisplayWidth…), sinon
	 * screenschanged() relirait l'ancienne */
	if (rrevbase >= 0)
		XRRUpdateConfiguration(e);
	/* la taille totale a changé (xrandr) */
	refairefond();
	sw = ev->width;
	sh = ev->height;
	screenschanged();
}

/* Événements RandR : écran branché / débranché / redimensionné */
static void
randrevent(XEvent *e)
{
	static const char *ecranscmd[] = { "linlux-ecrans", NULL };

	if (e->type == rrevbase + RRScreenChangeNotify) {
		XRRUpdateConfiguration(e);
		screenschanged();
	} else if (e->type == rrevbase + RRNotify) {
		if (((XRRNotifyEvent *)e)->subtype == RRNotify_OutputChange) {
			/* un écran a été branché / débranché, ou la VM propose une
			 * nouvelle taille : linlux-ecrans allume ce qu'il faut */
			Arg a = { .v = ecranscmd };
			spawn(&a);
		}
		screenschanged();
	}
}

static void
enternotify(XEvent *e)
{
	XCrossingEvent *ev = &e->xcrossing;
	Client *c;

	if ((ev->mode != NotifyNormal || ev->detail == NotifyInferior) && ev->window != root)
		return;
	/* le focus suit la souris (même d'un écran à l'autre) */
	if ((c = wintoclient(ev->window)) && wsmon(c->ws) >= 0 && c != focused)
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
	/* Super toute seule, pour détecter le double appui */
	for (i = 0; i < LENGTH(tapkeys); i++) {
		if (!(tapcodes[i] = XKeysymToKeycode(dpy, tapkeys[i])))
			continue;
		for (j = 0; j < 4; j++)
			XGrabKey(dpy, tapcodes[i], mods[j], root, True,
			         GrabModeAsync, GrabModeAsync);
	}
}

static int
istapkey(KeyCode k)
{
	unsigned int i;

	for (i = 0; i < LENGTH(tapcodes); i++)
		if (k && tapcodes[i] == k)
			return 1;
	return 0;
}

/* Double appui sur Super (comme Spotlight sur Mac) : deux appuis courts,
 * sans autre touche ni clic entre les deux -> recherche d'applis. */
static void
keyrelease(XEvent *e)
{
	XKeyEvent *ev = &e->xkey;

	if (!istapkey(ev->keycode) || !tapdown)
		return;
	tapdown = 0;
	if (tapother || ev->time - taptime > 300) {  /* pas un appui court */
		lasttap = 0;
		return;
	}
	if (lasttap && ev->time - lasttap < doubletap) {
		Arg a = { .v = searchcmd };
		lasttap = 0;
		spawn(&a);
	} else {
		lasttap = ev->time;
	}
}

static void
keypress(XEvent *e)
{
	unsigned int i;

	if (istapkey(e->xkey.keycode)) {
		if (!tapdown) {  /* (la répétition automatique renvoie des appuis) */
			tapdown = 1;
			tapother = 0;
			taptime = e->xkey.time;
		}
		return;
	}
	tapother = 1;  /* Super + autre touche : ce n'est pas un double appui */
	lasttap = 0;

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
			if (!c->sticky && ispip(c)) {  /* titre « Picture-in-Picture » arrivé après coup */
				setsticky(c, 1, 1);
				arrange();
			}
			if (wsmon(c->ws) >= 0 && c == sel[c->ws])
				drawbars();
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
	if (rrevbase >= 0 && (e->type == rrevbase + RRScreenChangeNotify
	                   || e->type == rrevbase + RRNotify)) {
		randrevent(e);
		return;
	}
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
		if (e->xexpose.count == 0 && bartomon(e->xexpose.window) >= 0)
			drawbar(&mons[bartomon(e->xexpose.window)]);
		break;
	case KeyPress:         keypress(e); break;
	case KeyRelease:       keyrelease(e); break;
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
	Client *c = sel[CURWS];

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

	if (!sel[CURWS] || !(c = neighbour(sel[CURWS], arg->i, 0)))
		return;
	focus(c);
	restack();
}

static void
movestack(const Arg *arg)
{
	Client *s = sel[CURWS], *c;

	if (!s || !istiled(s) || !(c = neighbour(s, arg->i, 1)) || c == s)
		return;
	swapclients(s, c);
	arrange();
}

static void
setmfact(const Arg *arg)
{
	float f = mfact[CURWS] + arg->f;
	Client *s = sel[CURWS];

	if (layout[CURWS] == LayoutBSP) {  /* agrandit / rétrécit la fenêtre active */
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
	mfact[CURWS] = f;
	arrange();
}

/* Met la fenêtre active à la place principale (ou l'échange avec la suivante) */
static void
zoom(const Arg *arg)
{
	Client *s = sel[CURWS], *m;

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
	if (layout[CURWS] == LayoutMonocle) {
		layout[CURWS] = prevlayout[CURWS];
	} else {
		prevlayout[CURWS] = layout[CURWS];
		layout[CURWS] = LayoutMonocle;
	}
	arrange();
}

/* Retourne la découpe de la fenêtre active (côte à côte <-> haut/bas) */
static void
rotatesplit(const Arg *arg)
{
	Client *s = sel[CURWS];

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
	layout[CURWS] = (layout[CURWS] + 1) % LayoutLast;
	arrange();
}

static void
togglefloating(const Arg *arg)
{
	Client *c = sel[CURWS];

	(void)arg;
	if (!c || c->fullscreen)
		return;
	c->floating = !c->floating;
	if (c->floating) {
		c->fx = c->x; c->fy = c->y; c->fw = c->w; c->fh = c->h;
	}
	arrange();
}

/* Place la fenêtre c sur tout un côté de l'écran (dir : 0 gauche, 1 droite,
 * 2 haut, 3 bas) : nouvelle découpe à la racine de l'arbre, et en tête ou
 * en fin de liste pour les autres dispositions.
 *
 *   Super+← :  [ c | reste ]      Super+↓ :  [ reste ]
 *                                            [   c   ]
 */
static void
snapside(Client *c, int dir)
{
	Node *leaf, *s, *r;
	Client **pp;
	int debut = dir == 0 || dir == 2;

	treeremove(c);
	/* place dans la liste : en tête (←, ↑) ou à la fin (→, ↓) */
	for (pp = &clients; *pp != c; pp = &(*pp)->next);
	*pp = c->next;
	if (debut) {
		c->next = clients;
		clients = c;
	} else {
		c->next = NULL;
		for (pp = &clients; *pp; pp = &(*pp)->next);
		*pp = c;
	}
	if (!(leaf = calloc(1, sizeof *leaf)))
		die("plus de mémoire");
	leaf->c = c;
	c->leaf = leaf;
	if (!(r = tree[c->ws])) {
		tree[c->ws] = leaf;
		return;
	}
	if (!(s = calloc(1, sizeof *s)))
		die("plus de mémoire");
	s->ratio = 0.5;
	s->vert = dir < 2;
	s->a = debut ? leaf : r;
	s->b = debut ? r : leaf;
	r->parent = leaf->parent = s;
	tree[c->ws] = s;
}

/* Super + flèche :
 *   - fenêtre flottante : elle reprend sa place dans la mosaïque, sur le
 *     côté de l'écran indiqué par la flèche ;
 *   - fenêtre en mosaïque : elle échange sa place avec sa voisine dans
 *     cette direction (ou, s'il n'y en a pas, prend tout ce côté de l'écran). */
static void
snapdir(const Arg *arg)
{
	Client *c = sel[CURWS], *t, *best = NULL;
	int dir = arg->i, cx, cy, d, bestd = 0;

	if (!c || c->fullscreen || c->ws != CURWS)
		return;
	if (c->floating) {
		c->floating = 0;
		snapside(c, dir);
		arrange();
		focus(c);
		return;
	}
	cx = c->x + c->w / 2;
	cy = c->y + c->h / 2;
	for (t = clients; t; t = t->next) {
		int tx = t->x + t->w / 2, ty = t->y + t->h / 2, dx = tx - cx, dy = ty - cy;
		if (t == c || !istiled(t))
			continue;
		/* dans la bonne direction, et plus dans cet axe que dans l'autre */
		if ((dir == 0 && !(dx < 0 && -dx >= abs(dy) / 2)) ||
		    (dir == 1 && !(dx > 0 &&  dx >= abs(dy) / 2)) ||
		    (dir == 2 && !(dy < 0 && -dy >= abs(dx) / 2)) ||
		    (dir == 3 && !(dy > 0 &&  dy >= abs(dx) / 2)))
			continue;
		d = abs(dx) + abs(dy);
		if (!best || d < bestd) {
			best = t;
			bestd = d;
		}
	}
	if (best)
		swapclients(c, best);
	else if (c->leaf && c->leaf != tree[c->ws])
		snapside(c, dir);
	else
		return;
	arrange();
	focus(c);
}

/* Super + S : épingler la fenêtre active (visible sur tous les bureaux,
 * au-dessus des autres), ou la désépingler */
static void
togglesticky(const Arg *arg)
{
	Client *c = sel[CURWS];

	(void)arg;
	if (!c || c->fullscreen)
		return;
	setsticky(c, !c->sticky, 0);
	arrange();
	focus(c);
}

static void
togglefullscreen(const Arg *arg)
{
	(void)arg;
	if (sel[CURWS])
		setfullscreen(sel[CURWS], !sel[CURWS]->fullscreen);
}

/* Affiche le bureau N sur l'écran actif. S'il est déjà affiché sur un
 * autre écran, on va simplement sur cet écran (la souris suit). */
static void
view(const Arg *arg)
{
	int m = wsmon(arg->i);

	if (m == selmon)
		return;
	if (m >= 0) {
		selmon = m;
		focus(NULL);
		warpto(m);
		return;
	}
	CURWS = arg->i;
	arrange();
	focus(NULL);
}

static void
sendtows(const Arg *arg)
{
	Client *c = sel[CURWS];

	if (!c || arg->i == CURWS)
		return;
	treeremove(c);  /* arrange() la remettra dans l'arbre du nouveau bureau */
	c->ws = arg->i;
	sel[CURWS] = NULL;
	XSetWindowBorder(dpy, c->win, cbnormal.pixel);
	focused = NULL;
	focus(NULL);
	arrange();
}

/* Écran suivant (+1) / précédent (-1) */
static void
focusmon(const Arg *arg)
{
	if (nmons < 2)
		return;
	selmon = (selmon + arg->i + nmons) % nmons;
	focus(NULL);
	warpto(selmon);
}

/* Envoie la fenêtre active sur l'écran suivant / précédent (elle garde le focus) */
static void
sendtomon(const Arg *arg)
{
	Client *c = sel[CURWS];
	int m;

	if (!c || nmons < 2)
		return;
	m = (selmon + arg->i + nmons) % nmons;
	if (c->sticky) {  /* épinglée : on la déplace avec sa position sur l'écran */
		c->fx += mons[m].x - mons[selmon].x;
		c->fy += mons[m].y - mons[selmon].y;
	}
	treeremove(c);
	sel[CURWS] = NULL;
	c->ws = mons[m].ws;
	focus(c);
	arrange();
	warpto(m);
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

/* Curseur du thème (Adwaita…), à la même taille que dans les applis.
 * Les anciens curseurs X (XCreateFontCursor) ne servent qu'en secours :
 * ils sont minuscules et ne suivent pas le thème, d'où des curseurs de
 * tailles différentes selon l'endroit où se trouve la souris. */
static Cursor
loadcursor(const char *name, unsigned int shape)
{
	Cursor c = XcursorLibraryLoadCursor(dpy, name);

	return c ? c : XCreateFontCursor(dpy, shape);
}

/* Écran haute résolution : Xft.dpi (réglé par linwm-session) vaut 192
 * au lieu de 96 -> bordures, espaces et marges deux fois plus grands */
static void
setscale(void)
{
	const char *v = XGetDefault(dpy, "Xft", "dpi");
	int dpi = v ? atoi(v) : 96, scale = (dpi + 48) / 96;

	if (scale < 1)
		scale = 1;
	borderpx *= scale;
	gappx *= scale;
	barpad *= scale;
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
	setscale();

	/* la taille de la police suit Xft.dpi : la barre grandit avec elle */
	if (!(xfont = XftFontOpenName(dpy, screen, fontname))
	&& !(xfont = XftFontOpenName(dpy, screen, "monospace:size=10")))
		die("impossible de charger une police");
	bh = xfont->ascent + xfont->descent + barpad;

	alloccolor(col_bg, &cbg);
	alloccolor(col_fg, &cfg);
	alloccolor(col_selbg, &cselbg);
	alloccolor(col_selfg, &cselfg);
	alloccolor(col_bfocus, &cbfocus);
	alloccolor(col_bnormal, &cbnormal);
	gc = XCreateGC(dpy, root, 0, NULL);
	cursor = loadcursor("left_ptr", XC_left_ptr);
	curmove = loadcursor("fleur", XC_fleur);
	curhresize = loadcursor("sb_h_double_arrow", XC_sb_h_double_arrow);
	curvresize = loadcursor("sb_v_double_arrow", XC_sb_v_double_arrow);
	curresize = loadcursor("bottom_right_corner", XC_bottom_right_corner);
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
	netatom[NetWMSticky] = XInternAtom(dpy, "_NET_WM_STATE_STICKY", False);
	netatom[NetWMAbove] = XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False);
	netatom[NetWMMoveResize] = XInternAtom(dpy, "_NET_WM_MOVERESIZE", False);
	wmrole = XInternAtom(dpy, "WM_WINDOW_ROLE", False);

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

	/* les écrans (Xinerama), et RandR pour être prévenu quand ils changent */
	updatemonitors();
	{
		int rrerr;
		if (XRRQueryExtension(dpy, &rrevbase, &rrerr))
			XRRSelectInput(dpy, root, RRScreenChangeNotifyMask
			               | RRCrtcChangeNotifyMask | RROutputChangeNotifyMask);
		else
			rrevbase = -1;
	}
	updatestatus();

	wa.cursor = cursor;
	wa.event_mask = ButtonPressMask | PointerMotionMask  /* clics et survol des espaces */
	              | SubstructureRedirectMask | SubstructureNotifyMask | StructureNotifyMask
	              | PropertyChangeMask | EnterWindowMask;
	XChangeWindowAttributes(dpy, root, CWEventMask | CWCursor, &wa);
	/* sans ça, garder Super enfoncée enverrait des « relâchés » répétés
	 * qui ressembleraient à des appuis courts */
	XkbSetDetectableAutoRepeat(dpy, True, NULL);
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
		XMoveWindow(dpy, c->win, mons[0].x + gappx, mons[0].y + bh + gappx);
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		treeremove(c);
		free(c);
	}
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	XftDrawDestroy(bardraw);
	XFreePixmap(dpy, barpm);
	while (nmons > 0)
		XDestroyWindow(dpy, mons[--nmons].barwin);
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
