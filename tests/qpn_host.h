#ifndef qpn_port_h
#define qpn_port_h
#include <stdint.h>
#define Q_NFSM
#define Q_ROM_NOT_GNUC
#ifndef Q_PARAM_SIZE
#define Q_PARAM_SIZE 1
#endif
#define QF_TIMEEVT_CTR_SIZE 2
#ifndef QF_MAX_ACTIVE
#define QF_MAX_ACTIVE 6
#endif
#define QF_INT_DISABLE() ((void)0)
#define QF_INT_ENABLE() ((void)0)
#include "qepn.h"
#include "qfn.h"
#endif
