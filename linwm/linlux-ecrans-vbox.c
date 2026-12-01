/*
 * linlux-ecrans-vbox — taille d'écran automatique sous VirtualBox, sans les
 * additions invité (Debian ne fournit plus VBoxClient).
 *
 * Sous VirtualBox (carte VMSVGA), la nouvelle taille de la fenêtre de la VM
 * n'arrive pas toute seule au pilote graphique : il faut la lire auprès de
 * VirtualBox (/dev/vboxuser ou /dev/vboxguest, module vboxguest du noyau) et
 * la transmettre au pilote vmwgfx (ioctl DRM_VMW_UPDATE_LAYOUT). Le pilote
 * annonce alors une nouvelle résolution préférée, linwm le voit et lance
 * linlux-ecrans, qui l'applique. C'est ce que fait « VBoxClient --vmsvga ».
 *
 * Lancé par linlux-ecrans (un seul exemplaire tourne sur la machine).
 *   linlux-ecrans-vbox          tourne en tâche de fond
 *   linlux-ecrans-vbox -f       reste au premier plan et affiche ce qu'il fait
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <linux/vboxguest.h>
#include <drm/drm.h>
#include <drm/vmwgfx_drm.h>

/* (pas dans les en-têtes publics du noyau : valeurs de VirtualBox, VMMDev.h) */
#define REQ_HDR_VERSION         0x10001
#define EVT_DISPLAY_CHANGE      (1u << 2)   /* VMMDEV_EVENT_DISPLAY_CHANGE_REQUEST */
#define CAP_GRAPHICS            (1u << 2)   /* VMMDEV_GUEST_SUPPORTS_GRAPHICS */
#define DISP_DISABLED           (1u << 1)   /* VMMDEV_DISPLAY_DISABLED */
#define MAX_ECRANS              16
#define IOCTL_LAYOUT  DRM_IOW(DRM_COMMAND_BASE + DRM_VMW_UPDATE_LAYOUT, struct drm_vmw_update_layout_arg)

struct req_hdr {                /* VMMDevRequestHeader (recouvre vbg_ioctl_hdr) */
	uint32_t size, version;
	int32_t type, rc;
	uint32_t reserved1, requestor;
};

struct req_multi {              /* VMMDevDisplayChangeRequestMulti (n° 81) */
	struct req_hdr h;
	uint32_t ack, n;
	struct {
		uint32_t flags, id;
		int32_t x, y;
		uint32_t cx, cy, bpp;
	} d[MAX_ECRANS];
};

struct req_2 {                  /* VMMDevDisplayChangeRequest2 (n° 54), hôtes anciens */
	struct req_hdr h;
	uint32_t cx, cy, bpp, ack, display;
};

static int verbeux;

#define dire(...) do { if (verbeux) { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static int vmm(int fd, void *req, uint32_t taille, int32_t type)
{
	struct req_hdr *h = req;
	h->size = taille;
	h->version = REQ_HDR_VERSION;
	h->type = type;
	h->rc = -1;
	h->reserved1 = h->requestor = 0;
	if (ioctl(fd, VBG_IOCTL_VMMDEV_REQUEST(taille), req) < 0)
		return -1;
	return h->rc >= 0 ? 0 : -1;
}

static void entete(struct vbg_ioctl_hdr *h, uint32_t taille)
{
	memset(h, 0, sizeof *h);
	h->size_in = h->size_out = taille;
	h->version = VBG_IOCTL_HDR_VERSION;
	h->type = VBG_IOCTL_HDR_TYPE_DEFAULT;
}

/* Carte graphique vmwgfx (nœud de rendu de préférence) */
static int ouvrir_vmwgfx(void)
{
	static const char *modeles[] = { "/dev/dri/renderD%d", "/dev/dri/card%d" };
	for (unsigned m = 0; m < 2; m++)
		for (int i = 0; i < 8; i++) {
			char chemin[32], nom[16] = "";
			snprintf(chemin, sizeof chemin, modeles[m], m ? i : 128 + i);
			int fd = open(chemin, O_RDWR | O_CLOEXEC);
			if (fd < 0)
				continue;
			struct drm_version v = { .name = nom, .name_len = sizeof nom - 1 };
			if (ioctl(fd, DRM_IOCTL_VERSION, &v) == 0 && strcmp(nom, "vmwgfx") == 0) {
				dire("pilote vmwgfx : %s", chemin);
				return fd;
			}
			close(fd);
		}
	return -1;
}

/* Tailles demandées par VirtualBox → rects[] ; renvoie le nombre d'écrans
 * allumés, 0 si rien d'utilisable, -1 en cas d'erreur. */
static int lire_tailles(int vb, struct drm_vmw_rect *rects)
{
	static int multi = 1;
	int n = 0;

	if (multi) {
		struct req_multi r;
		memset(&r, 0, sizeof r);
		r.ack = EVT_DISPLAY_CHANGE;
		r.n = MAX_ECRANS;
		if (vmm(vb, &r, sizeof r, 81) == 0) {
			int32_t x = 0;
			for (uint32_t i = 0; i < r.n && i < MAX_ECRANS; i++) {
				dire("écran %u : %ux%u%s", r.d[i].id, r.d[i].cx, r.d[i].cy,
				     r.d[i].flags & DISP_DISABLED ? " (éteint)" : "");
				if ((r.d[i].flags & DISP_DISABLED) || !r.d[i].cx || !r.d[i].cy)
					continue;
				/* côte à côte : linlux-ecrans refait la disposition */
				rects[n] = (struct drm_vmw_rect){ x, 0, r.d[i].cx, r.d[i].cy };
				x += r.d[i].cx;
				n++;
			}
			return n;
		}
		dire("demande multi-écrans refusée, on passe à l'ancienne");
		multi = 0;
	}
	struct req_2 r;
	memset(&r, 0, sizeof r);
	r.ack = EVT_DISPLAY_CHANGE;
	if (vmm(vb, &r, sizeof r, 54) < 0)
		return -1;
	dire("écran 0 : %ux%u", r.cx, r.cy);
	if (!r.cx || !r.cy)
		return 0;
	rects[0] = (struct drm_vmw_rect){ 0, 0, r.cx, r.cy };
	return 1;
}

static void appliquer(int vb, int drm)
{
	struct drm_vmw_rect rects[MAX_ECRANS];
	static struct drm_vmw_rect avant[MAX_ECRANS];
	static int n_avant = -1;
	int n = lire_tailles(vb, rects);
	if (n <= 0)
		return;
	if (n == n_avant && memcmp(rects, avant, n * sizeof *rects) == 0)
		return;
	struct drm_vmw_update_layout_arg arg = {
		.num_outputs = n, .rects = (uintptr_t)rects,
	};
	if (ioctl(drm, IOCTL_LAYOUT, &arg) < 0) {
		dire("DRM_VMW_UPDATE_LAYOUT : %s", strerror(errno));
		return;
	}
	memcpy(avant, rects, n * sizeof *rects);
	n_avant = n;
	dire("nouvelle disposition transmise (%d écran%s)", n, n > 1 ? "s" : "");
}

int main(int argc, char **argv)
{
	verbeux = argc > 1 && strcmp(argv[1], "-f") == 0;

	/* Un seul exemplaire sur la machine : nom réservé dans l'espace abstrait */
	int verrou = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	static const char nom[] = "linlux-ecrans-vbox";
	memcpy(a.sun_path + 1, nom, sizeof nom - 1);
	if (verrou < 0 || bind(verrou, (struct sockaddr *)&a,
	                       offsetof(struct sockaddr_un, sun_path) + sizeof nom) < 0) {
		dire("déjà lancé");
		return 0;
	}

	int vb = open("/dev/vboxuser", O_RDWR | O_CLOEXEC);
	if (vb < 0)
		vb = open("/dev/vboxguest", O_RDWR | O_CLOEXEC);
	if (vb < 0) {
		dire("pas de /dev/vboxuser ni /dev/vboxguest utilisable (pas VirtualBox ?)");
		return 1;
	}
	int drm = ouvrir_vmwgfx();
	if (drm < 0) {
		dire("pas de carte vmwgfx (carte graphique de la VM autre que VMSVGA ?)");
		return 1;
	}

	struct vbg_ioctl_change_filter f;
	entete(&f.hdr, sizeof f);
	f.u.in.or_mask = EVT_DISPLAY_CHANGE;
	f.u.in.not_mask = 0;
	if (ioctl(vb, VBG_IOCTL_CHANGE_FILTER_MASK, &f) < 0 || f.hdr.rc < 0) {
		dire("filtre d'événements refusé : %s", strerror(errno));
		return 1;
	}
	/* « l'invité gère l'affichage » : VirtualBox envoie alors les tailles
	 * (et active « Ajuster automatiquement la taille de l'écran ») */
	struct vbg_ioctl_set_guest_caps c;
	entete(&c.hdr, sizeof c);
	c.u.in.or_mask = CAP_GRAPHICS;
	c.u.in.not_mask = 0;
	if (ioctl(vb, VBG_IOCTL_CHANGE_GUEST_CAPABILITIES, &c) < 0 || c.hdr.rc < 0)
		dire("capacité graphique refusée : %s (on continue)", strerror(errno));

	if (!verbeux && daemon(0, 0) < 0)
		return 1;

	appliquer(vb, drm);         /* taille déjà demandée avant notre lancement */
	for (;;) {
		struct vbg_ioctl_wait_for_events w;
		entete(&w.hdr, sizeof w);
		w.u.in.timeout_ms = UINT32_MAX;
		w.u.in.events = EVT_DISPLAY_CHANGE;
		if (ioctl(vb, VBG_IOCTL_WAIT_FOR_EVENTS, &w) < 0) {
			if (errno == EINTR || errno == ETIMEDOUT)
				continue;
			dire("attente : %s", strerror(errno));
			sleep(1);
			continue;
		}
		if (w.u.out.events & EVT_DISPLAY_CHANGE)
			appliquer(vb, drm);
	}
}
