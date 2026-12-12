#ifndef SUPPORT_OP_CONTROLLER_H
#define SUPPORT_OP_CONTROLLER_H

void support_op_init(void);
/* Called exactly once per Timer0 compare interrupt. */
void support_op_tick(void);

#endif
