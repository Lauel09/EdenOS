/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The SIM, the host side of the CAM shim.
 */
#ifndef EDEN_CAM_SIM_H
#define EDEN_CAM_SIM_H

#include <cam/cam_ccb.h>

struct cam_sim;
struct cam_devq {
	int	unused;
};
typedef void sim_action_func(struct cam_sim *, union ccb *);
typedef void sim_poll_func(struct cam_sim *);

struct cam_sim {
	sim_action_func *action;
	void   *softc;
	struct mtx *mtx;
	const char *name;
	int	unit;
	int	path;
	int	refcount;
};

struct cam_devq *cam_simq_alloc(int);
void	cam_simq_free(struct cam_devq *);
struct cam_sim *cam_sim_alloc(sim_action_func *, sim_poll_func *, const char *,
	    void *, int, struct mtx *, int, int, struct cam_devq *);
void	cam_sim_free(struct cam_sim *, int);
int	xpt_bus_register(struct cam_sim *, void *, int);
int	xpt_bus_deregister(int);

#define	cam_sim_softc(sim) ((sim)->softc)
#define	cam_sim_name(sim) ((sim)->name)
#define	cam_sim_unit(sim) ((sim)->unit)
#define	cam_sim_path(sim) ((sim)->path)

#endif
