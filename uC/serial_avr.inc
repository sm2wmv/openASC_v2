/* SPDX-License-Identifier: GPL-3.0-or-later
 * Private UART implementation shared by the internal and PC link facades.
 * Macros bind each translation unit to its own state and USART registers.
 */
static uint8_t wire[SL_FRAME_MAX], wire_length, wire_position;
static uint8_t serial_port_poll(void)
{
    if (wire_length && !link.transmitting) {
        LINK_CONTROL &= (uint8_t)~((1U << 5) | (1U << 6) | (1U << 3));
        wire_length = wire_position = 0;
        LINK_CONTROL |= (1U << 3);
    }
    if (wire_length) return 0;
    wire_length = sl_next_tx(&link, wire);
    if (!wire_length) return 0;
    wire_position = 0;
    LINK_STATUS = (1U << 6); /* Clear TXC, normal speed. */
    LINK_CONTROL = (LINK_CONTROL & (uint8_t)~(1U << 6)) | (1U << 5);
    return 1;
}
ISR(LINK_RX_VECTOR)
{
    uint8_t status = LINK_STATUS, byte = LINK_DATA;
    if (status & ((1U << 4) | (1U << 3) | (1U << 2))) sl_rx_error(&link);
    else sl_rx_byte(&link, byte);
}
ISR(LINK_DATA_VECTOR)
{
    if (wire_position < wire_length) {
        LINK_DATA = wire[wire_position++];
        if (wire_position == wire_length) {
            LINK_STATUS = (1U << 6);
            LINK_CONTROL = (LINK_CONTROL & (uint8_t)~(1U << 5)) | (1U << 6);
        }
    } else LINK_CONTROL &= (uint8_t)~(1U << 5);
}
ISR(LINK_TX_VECTOR)
{
    LINK_CONTROL &= (uint8_t)~(1U << 6);
    if (wire_length && wire_position == wire_length) {
        wire_length = wire_position = 0;
        sl_tx_complete(&link);
    }
}
