#ifndef STM32F401XX_USART_REGS_H
#define STM32F401XX_USART_REGS_H

/**
 * @file stm32f401xx_USART_regs.h
 * @brief Private register bit definitions and internal validation helpers
 *        for the STM32F401xD/xE USART driver.
 *
 * @warning Internal driver header. Include ONLY from stm32f401xx_USART_driver.c.
 *          Do not include from application code or public headers.
 */

#include <stddef.h>
#include <stdint.h>
#include "stm32f401xx.h"

/* ============================================================================
 * USART_SR — Status Register (Offset: 0x00, Reset: 0x00C0 0000)
 * ============================================================================ */

#define USART_SR_PE_POS          0U  /* Parity error (r; clear: read SR then DR) */
#define USART_SR_FE_POS          1U  /* Framing error (r; clear: read SR then DR) */
#define USART_SR_NF_POS          2U  /* Noise detected flag (r; clear: read SR then DR) */
#define USART_SR_ORE_POS         3U  /* Overrun error (r; clear: read SR then DR) */
#define USART_SR_IDLE_POS        4U  /* IDLE line detected (r; clear: read SR then DR) */
#define USART_SR_RXNE_POS        5U  /* Read data register not empty (rc_w0 / read DR) */
#define USART_SR_TC_POS          6U  /* Transmission complete (rc_w0 / read SR then write DR) */
#define USART_SR_TXE_POS         7U  /* Transmit data register empty (r; clear: write DR) */
#define USART_SR_LBD_POS         8U  /* LIN break detection flag (rc_w0) */
#define USART_SR_CTS_POS         9U  /* CTS flag (rc_w0) */

#define USART_SR_PE_MSK          (1UL << USART_SR_PE_POS)
#define USART_SR_FE_MSK          (1UL << USART_SR_FE_POS)
#define USART_SR_NF_MSK          (1UL << USART_SR_NF_POS)
#define USART_SR_ORE_MSK         (1UL << USART_SR_ORE_POS)
#define USART_SR_IDLE_MSK        (1UL << USART_SR_IDLE_POS)
#define USART_SR_RXNE_MSK        (1UL << USART_SR_RXNE_POS)
#define USART_SR_TC_MSK          (1UL << USART_SR_TC_POS)
#define USART_SR_TXE_MSK         (1UL << USART_SR_TXE_POS)
#define USART_SR_LBD_MSK         (1UL << USART_SR_LBD_POS)
#define USART_SR_CTS_MSK         (1UL << USART_SR_CTS_POS)

/* Bitmask of rc_w0 (write-0-to-clear) flags in USART_SR */
#define USART_SR_RC_W0_MSK       (USART_SR_CTS_MSK | USART_SR_LBD_MSK | \
                                  USART_SR_TC_MSK  | USART_SR_RXNE_MSK)

/* ============================================================================
 * USART_DR — Data Register (Offset: 0x04, Reset: 0x0000 0000)
 * ============================================================================ */

#define USART_DR_DATA_9BIT_MSK   0x01FFU
#define USART_DR_DATA_8BIT_MSK   0x00FFU
#define USART_DR_DATA_7BIT_MSK   0x007FU

/* ============================================================================
 * USART_BRR — Baud Rate Register (Offset: 0x08, Reset: 0x0000 0000)
 * ============================================================================ */

#define USART_BRR_DIV_FRAC_POS   0U
#define USART_BRR_DIV_MANT_POS   4U

#define USART_BRR_DIV_FRAC_OVER16_MSK  0x0FU
#define USART_BRR_DIV_FRAC_OVER8_MSK   0x07U /* Bit 3 must be kept cleared when OVER8=1 */
#define USART_BRR_DIV_MANT_MAX         0x0FFFU

/* ============================================================================
 * USART_CR1 — Control Register 1 (Offset: 0x0C, Reset: 0x0000 0000)
 * ============================================================================ */

#define USART_CR1_SBK_POS        0U  /* Send break */
#define USART_CR1_RWU_POS        1U  /* Receiver wakeup */
#define USART_CR1_RE_POS         2U  /* Receiver enable */
#define USART_CR1_TE_POS         3U  /* Transmitter enable */
#define USART_CR1_IDLEIE_POS     4U  /* IDLE interrupt enable */
#define USART_CR1_RXNEIE_POS     5U  /* RXNE interrupt enable */
#define USART_CR1_TCIE_POS       6U  /* Transmission complete interrupt enable */
#define USART_CR1_TXEIE_POS      7U  /* TXE interrupt enable */
#define USART_CR1_PEIE_POS       8U  /* PE interrupt enable */
#define USART_CR1_PS_POS         9U  /* Parity selection (0: even, 1: odd) */
#define USART_CR1_PCE_POS        10U /* Parity control enable */
#define USART_CR1_WAKE_POS       11U /* Wakeup method */
#define USART_CR1_M_POS          12U /* Word length (0: 8 bits, 1: 9 bits) */
#define USART_CR1_UE_POS         13U /* USART enable */
#define USART_CR1_OVER8_POS      15U /* Oversampling mode (0: 16x, 1: 8x) */

/* ============================================================================
 * USART_CR2 — Control Register 2 (Offset: 0x10, Reset: 0x0000 0000)
 * ============================================================================ */

#define USART_CR2_ADD_POS        0U  /* Address of the USART node [3:0] */
#define USART_CR2_LBDL_POS       5U  /* LIN break detection length */
#define USART_CR2_LBDIE_POS      6U  /* LIN break detection interrupt enable */
#define USART_CR2_LBCL_POS       8U  /* Last bit clock pulse */
#define USART_CR2_CPHA_POS       9U  /* Clock phase */
#define USART_CR2_CPOL_POS       10U /* Clock polarity */
#define USART_CR2_CLKEN_POS      11U /* Clock enable */
#define USART_CR2_STOP_POS       12U /* STOP bits [13:12] */
#define USART_CR2_LINEN_POS      14U /* LIN mode enable */

#define USART_CR2_STOP_MSK       (0x3UL << USART_CR2_STOP_POS)

/* Hardware encodings for USART_CR2.STOP[1:0] (RM0368 §19.6.5) */
#define USART_CR2_STOP_1         0x0UL /* 00: 1 stop bit */
#define USART_CR2_STOP_0_5       0x1UL /* 01: 0.5 stop bit */
#define USART_CR2_STOP_2         0x2UL /* 10: 2 stop bits */
#define USART_CR2_STOP_1_5       0x3UL /* 11: 1.5 stop bits */

/* ============================================================================
 * USART_CR3 — Control Register 3 (Offset: 0x14, Reset: 0x0000 0000)
 * ============================================================================ */

#define USART_CR3_EIE_POS        0U  /* Error interrupt enable (DMA RX multibuffer) */
#define USART_CR3_IREN_POS       1U  /* IrDA mode enable */
#define USART_CR3_IRLP_POS       2U  /* IrDA low-power */
#define USART_CR3_HDSEL_POS      3U  /* Half-duplex selection */
#define USART_CR3_NACK_POS       4U  /* Smartcard NACK enable */
#define USART_CR3_SCEN_POS       5U  /* Smartcard mode enable */
#define USART_CR3_DMAR_POS       6U  /* DMA enable receiver */
#define USART_CR3_DMAT_POS       7U  /* DMA enable transmitter */
#define USART_CR3_RTSE_POS       8U  /* RTS enable */
#define USART_CR3_CTSE_POS       9U  /* CTS enable */
#define USART_CR3_CTSIE_POS      10U /* CTS interrupt enable */
#define USART_CR3_ONEBIT_POS     11U /* One sample bit method enable */

/* ============================================================================
 * USART_GTPR — Guard Time and Prescaler Register (Offset: 0x18, Reset: 0x0000)
 * ============================================================================ */

#define USART_GTPR_PSC_POS       0U  /* Prescaler value [7:0] */
#define USART_GTPR_GT_POS        8U  /* Guard time value [15:8] */

/* ============================================================================
 * Private Validation Macros
 * Note: Requires stm32f401xx_USART_driver.h to be included prior to this file
 *       in stm32f401xx_USART_driver.c.
 * ============================================================================ */

#define VALIDATE_USART_PORT(port)                                              \
    do {                                                                       \
        if ((port) == NULL ||                                                  \
            !((port) == USART1 || (port) == USART2 || (port) == USART6)) {     \
            return USART_ERR_INVALID_PORT;                                     \
        }                                                                      \
    } while (0)

#define VALIDATE_USART_MODE(mode)                                              \
    VALIDATE_ENUM((mode), USART_MODE_TXRX, USART_ERR_INVALID_MODE)

#define VALIDATE_USART_STOP_BITS(stop)                                         \
    VALIDATE_ENUM((stop), USART_STOPBITS_1_5, USART_ERR_INVALID_STOP_BITS)

#define VALIDATE_USART_WORD_LEN(wlen)                                          \
    VALIDATE_ENUM((wlen), USART_WORDLEN_9BITS, USART_ERR_INVALID_WORD_LENGTH)

#define VALIDATE_USART_PARITY(parity)                                          \
    VALIDATE_ENUM((parity), USART_PARITY_ODD, USART_ERR_INVALID_PARITY)

#define VALIDATE_USART_HW_FLOW(flow)                                           \
    VALIDATE_ENUM((flow), USART_FLOW_CTS_RTS, USART_ERR_INVALID_FLOW_CTRL)

#define VALIDATE_USART_OVERSAMPLING(over)                                      \
    VALIDATE_ENUM((over), USART_OVERSAMPLING_8, USART_ERR_INVALID_OVERSAMPLING)

#define VALIDATE_USART_ENABLED(port)                                           \
    VALIDATE_BIT_SET((port)->CR1, USART_CR1_UE_POS, USART_ERR_NOT_ENABLED)

#define VALIDATE_USART_TX_ENABLED(port)                                        \
    VALIDATE_BIT_SET((port)->CR1, USART_CR1_TE_POS, USART_ERR_TX_NOT_ENABLED)

#define VALIDATE_USART_RX_ENABLED(port)                                        \
    VALIDATE_BIT_SET((port)->CR1, USART_CR1_RE_POS, USART_ERR_RX_NOT_ENABLED)

#endif
