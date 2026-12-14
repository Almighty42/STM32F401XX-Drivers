#include "stm32f401xx_USART_driver.h"
#include "stm32f401xx.h"
#include "stm32f401xx_RCC_driver.h"
#include "stm32f401xx_SYSTIME_driver.h"
#include "stm32f401xx_USART_regs.h"
#include <stddef.h>
#include <stdint.h>

#define POLLING_TIMEOUT 100000

/**
 * @file stm32f401xx_USART_driver.c
 * @brief Implementation of the USART driver. The public API is documented in
 *        stm32f401xx_USART_driver.h.
 */

/* ---- Private data ---------------------------------------------------- */

#define USART_PORT_COUNT 3U

/* Port order matches the lookup table below. Bit positions are identical in
 * APBxENR and APBxRSTR (RM0368): USART1 = APB2[4], USART2 = APB1[17],
 * USART6 = APB2[5]. */
typedef struct
{
	USART_TypeDef* port;
	uint8_t rcc_bit;
	bool is_apb2;
} usart_hw_t;

static const usart_hw_t usart_hw[USART_PORT_COUNT] = {
    {USART1, 4U, true},
    {USART2, 17U, false},
    {USART6, 5U, true},
};

/* ---- Private: port lookup -------------------------------------------- */

/** Index of @p port in usart_hw[], or -1 if it is not a valid USART. */
static int32_t usart_port_index(const USART_TypeDef* port)
{
	for (size_t i = 0U; i < USART_PORT_COUNT; i++) {
		if (usart_hw[i].port == port) {
			return (int32_t)i;
		}
	}
	return -1;
}

/* ---- Private: validation --------------------------------------------- */

static inline bool usart_in_range(uint32_t value, uint32_t max)
{
	return value <= max;
}

/** Check every enum field of @p cfg. Touches no register. */
static USART_status_t usart_validate_config(const USART_config_t* cfg)
{
	if (!usart_in_range((uint32_t)cfg->mode, USART_MODE_TXRX)) {
		return USART_ERR_INVALID_MODE;
	}
	if (!usart_in_range((uint32_t)cfg->stop_bits, USART_STOPBITS_1_5)) {
		return USART_ERR_INVALID_STOP_BITS;
	}
	if (!usart_in_range((uint32_t)cfg->word_len, USART_WORDLEN_9BITS)) {
		return USART_ERR_INVALID_WORD_LENGTH;
	}
	if (!usart_in_range((uint32_t)cfg->parity, USART_PARITY_ODD)) {
		return USART_ERR_INVALID_PARITY;
	}
	if (!usart_in_range((uint32_t)cfg->flow_ctrl, USART_FLOW_CTS_RTS)) {
		return USART_ERR_INVALID_FLOW_CTRL;
	}
	if (!usart_in_range((uint32_t)cfg->oversampling,
	                    USART_OVERSAMPLING_8)) {
		return USART_ERR_INVALID_OVERSAMPLING;
	}
	return USART_OK;
}

/**
 * Compute USART_BRR from @p pclk_hz, @p baud_hz, and @p over (RM0368 §19.3.4).
 * Uses 64-bit rounded division so fractional overflow automatically carries
 * into DIV_Mantissa and 84 MHz APB2 clocks never overflow uint32_t.
 */
static USART_status_t usart_calc_brr(uint32_t pclk_hz, uint32_t baud_hz,
                                     USART_oversampling_t over,
                                     uint32_t* brr_out)
{
	if (pclk_hz == 0U || baud_hz == 0U) {
		return USART_ERR_INVALID_BAUD_RATE;
	}

	/* OVER8=0: div = round(16 * USARTDIV) = round(pclk / baud)
	 * OVER8=1: div = round( 8 * USARTDIV) = round(pclk / baud) */
	const uint64_t div = ((uint64_t)pclk_hz + (baud_hz / 2U)) / baud_hz;

	uint32_t mantissa;
	uint32_t frac;

	if (over == USART_OVERSAMPLING_8) {
		mantissa = (uint32_t)(div >> 3);
		frac =
		    (uint32_t)(div &
		               USART_BRR_DIV_FRAC_OVER8_MSK); /* bit 3 stays 0 */
	}
	else {
		mantissa = (uint32_t)(div >> 4);
		frac = (uint32_t)(div & USART_BRR_DIV_FRAC_OVER16_MSK);
	}

	if (mantissa < 1U || mantissa > USART_BRR_DIV_MANT_MAX) {
		return USART_ERR_INVALID_BAUD_RATE;
	}

	*brr_out = (mantissa << USART_BRR_DIV_MANT_POS) | frac;
	return USART_OK;
}

/* ---- Private: register builders -------------------------------------- */

static uint32_t usart_build_cr1(const USART_config_t* cfg)
{
	uint32_t cr1 = 0U;

	if (cfg->mode == USART_MODE_TX || cfg->mode == USART_MODE_TXRX) {
		SET_BIT(cr1, USART_CR1_TE_POS);
	}
	if (cfg->mode == USART_MODE_RX || cfg->mode == USART_MODE_TXRX) {
		SET_BIT(cr1, USART_CR1_RE_POS);
	}
	if (cfg->word_len == USART_WORDLEN_9BITS) {
		SET_BIT(cr1, USART_CR1_M_POS);
	}
	if (cfg->parity != USART_PARITY_NONE) {
		SET_BIT(cr1, USART_CR1_PCE_POS);
		if (cfg->parity == USART_PARITY_ODD) {
			SET_BIT(cr1, USART_CR1_PS_POS);
		}
	}
	if (cfg->oversampling == USART_OVERSAMPLING_8) {
		SET_BIT(cr1, USART_CR1_OVER8_POS);
	}
	/* UE and all interrupt-enable bits remain 0. */
	return cr1;
}

static uint32_t usart_build_cr2(const USART_config_t* cfg)
{
	/* Enum values match CR2.STOP[1:0] hardware encoding (verified by _Static_assert). */
	return ((uint32_t)cfg->stop_bits) << USART_CR2_STOP_POS;
}

static uint32_t usart_build_cr3(const USART_config_t* cfg)
{
	uint32_t cr3 = 0U;

	if (cfg->flow_ctrl == USART_FLOW_CTS ||
	    cfg->flow_ctrl == USART_FLOW_CTS_RTS) {
		SET_BIT(cr3, USART_CR3_CTSE_POS);
	}
	if (cfg->flow_ctrl == USART_FLOW_RTS ||
	    cfg->flow_ctrl == USART_FLOW_CTS_RTS) {
		SET_BIT(cr3, USART_CR3_RTSE_POS);
	}
	return cr3;
}

/* ---- Private: ring buffer -------------------------------------------- */

static inline bool usart_ring_args_valid(const uint8_t* buf, uint16_t size)
{
	return (buf == NULL && size == 0U) || (buf != NULL && size >= 2U);
}

static inline uint16_t usart_ring_next(uint16_t idx, uint16_t size)
{
	return (uint16_t)((idx + 1U) % size);
}

/* ---- Private: transfer helpers --------------------------------------- */

/** True when each frame occupies 2 bytes (9 data bits, no parity). */
static inline bool usart_is_9bit_raw(const USART_config_t* cfg)
{
	return cfg->word_len == USART_WORDLEN_9BITS &&
	       cfg->parity == USART_PARITY_NONE;
}

/** Load a little-endian 16-bit word from a byte buffer without aliasing UB. */
static inline uint16_t usart_load_u16_le(const uint8_t* p)
{
	return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8U));
}

/** Store a little-endian 16-bit word into a byte buffer without aliasing UB. */
static inline void usart_store_u16_le(uint8_t* p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xFFU);
	p[1] = (uint8_t)(v >> 8U);
}

/** Busy-wait until SR bit @p flag_pos sets, or @p timeout_ms elapses. */
static bool usart_wait_flag(const USART_TypeDef* port, uint32_t flag_pos,
                            uint32_t start_ms, uint32_t timeout_ms)
{
	while (!IS_BIT_SET(port->SR, flag_pos)) {
		if (SYSTIME_elapsed(start_ms, timeout_ms)) {
			return false;
		}
	}
	return true;
}

/* ---- Private: ISR helpers -------------------------------------------- */

/** Invoke the registered callback if present. */
static inline void usart_notify(USART_handle_t* h, USART_event_t ev)
{
	const USART_callback_t cb = h->cb;
	void* const ctx = h->ctx;
	if (cb != NULL) {
		cb(h, ev, ctx);
	}
}

/** Clear a single rc_w0 flag in USART_SR without disturbing other rc_w0 bits. */
static inline void usart_clear_sr_rc_w0(USART_TypeDef* port, uint32_t flag_msk)
{
	port->SR = USART_SR_RC_W0_MSK & ~flag_msk;
}

/** Dispatch latched RX error flags captured in @p sr. */
static void usart_report_rx_errors(USART_handle_t* h, uint32_t sr)
{
	if ((sr & USART_SR_PE_MSK) != 0U) {
		usart_notify(h, USART_EVENT_ERR_PE);
	}
	if ((sr & USART_SR_FE_MSK) != 0U) {
		usart_notify(h, USART_EVENT_ERR_FE);
	}
	if ((sr & USART_SR_NF_MSK) != 0U) {
		usart_notify(h, USART_EVENT_ERR_NF);
	}
	if ((sr & USART_SR_ORE_MSK) != 0U) {
		usart_notify(h, USART_EVENT_ERR_ORE);
	}
}

static void usart_isr_rxne(USART_handle_t* h, uint32_t sr)
{
	/* Reading DR clears RXNE and completes the SR-then-DR clear sequence
	 * for PE, FE, NF, and ORE (RM0368 §19.6.1). */
	const uint32_t dr = h->port->DR;

	usart_report_rx_errors(h, sr);

	const bool mask_7bit = (h->cfg.word_len == USART_WORDLEN_8BITS &&
	                        h->cfg.parity != USART_PARITY_NONE);

	if (h->rx_mode == USART_XFER_RING) {
		USART_ring_t* const rb = &h->rx_ring;
		if (rb->buf != NULL && rb->size >= 2U) {
			const uint8_t byte =
			    mask_7bit ? (uint8_t)(dr & USART_DR_DATA_7BIT_MSK)
			              : (uint8_t)(dr & USART_DR_DATA_8BIT_MSK);
			const uint16_t next =
			    usart_ring_next(rb->head, rb->size);
			if (next != rb->tail) {
				rb->buf[rb->head] = byte;
				rb->head = next;
			}
		}
	}
	else if (h->rx_mode == USART_XFER_ONESHOT) {
		if (h->rx_buf != NULL && h->rx_len > 0U) {
			if (usart_is_9bit_raw(&h->cfg)) {
				const uint16_t word =
				    (uint16_t)(dr & USART_DR_DATA_9BIT_MSK);
				usart_store_u16_le(h->rx_buf, word);
				h->rx_buf += 2U;
				h->rx_len =
				    (h->rx_len >= 2U) ? (h->rx_len - 2U) : 0U;
			}
			else {
				*h->rx_buf++ =
				    mask_7bit
				        ? (uint8_t)(dr & USART_DR_DATA_7BIT_MSK)
				        : (uint8_t)(dr &
				                    USART_DR_DATA_8BIT_MSK);
				h->rx_len--;
			}

			if (h->rx_len == 0U) {
				CLEAR_BIT(h->port->CR1, USART_CR1_RXNEIE_POS);
				h->rx_buf = NULL;
				h->rx_mode = USART_XFER_IDLE;
				usart_notify(h, USART_EVENT_RX_CMPLT);
			}
		}
	}
	else {
		CLEAR_BIT(h->port->CR1, USART_CR1_RXNEIE_POS);
	}
}

static void usart_isr_txe(USART_handle_t* h)
{
	if (h->tx_mode == USART_XFER_RING) {
		USART_ring_t* const tb = &h->tx_ring;
		if (tb->buf == NULL || tb->tail == tb->head) {
			CLEAR_BIT(h->port->CR1, USART_CR1_TXEIE_POS);
			h->tx_mode = USART_XFER_IDLE;
		}
		else {
			h->port->DR = (uint32_t)tb->buf[tb->tail];
			tb->tail = usart_ring_next(tb->tail, tb->size);
		}
	}
	else if (h->tx_mode == USART_XFER_ONESHOT) {
		if (h->tx_buf != NULL && h->tx_len > 0U) {
			if (usart_is_9bit_raw(&h->cfg)) {
				const uint16_t word =
				    usart_load_u16_le(h->tx_buf);
				h->port->DR =
				    (uint32_t)(word & USART_DR_DATA_9BIT_MSK);
				h->tx_buf += 2U;
				h->tx_len =
				    (h->tx_len >= 2U) ? (h->tx_len - 2U) : 0U;
			}
			else {
				h->port->DR = (uint32_t)(*h->tx_buf++);
				h->tx_len--;
			}

			if (h->tx_len == 0U) {
				CLEAR_BIT(h->port->CR1, USART_CR1_TXEIE_POS);
				SET_BIT(h->port->CR1, USART_CR1_TCIE_POS);
			}
		}
		else {
			CLEAR_BIT(h->port->CR1, USART_CR1_TXEIE_POS);
			h->tx_mode = USART_XFER_IDLE;
		}
	}
	else {
		CLEAR_BIT(h->port->CR1, USART_CR1_TXEIE_POS);
	}
}

static void usart_isr_tc(USART_handle_t* h)
{
	usart_clear_sr_rc_w0(h->port, USART_SR_TC_MSK);
	CLEAR_BIT(h->port->CR1, USART_CR1_TCIE_POS);

	if (h->tx_mode == USART_XFER_ONESHOT && h->tx_len == 0U) {
		h->tx_buf = NULL;
		h->tx_mode = USART_XFER_IDLE;
		usart_notify(h, USART_EVENT_TX_CMPLT);
	}
}

/* ---- Clock and initialisation ---------------------------------------- */

/* Reading APBxENR back after enabling gives the clock time to start
 * (STM32F401 errata: delay after an RCC peripheral clock enabling). */
USART_status_t USART_peri_clk_control(USART_TypeDef* port, bool enable)
{
	const int32_t idx = usart_port_index(port);
	if (idx < 0) {
		return USART_ERR_INVALID_PORT;
	}

	volatile uint32_t* const enr =
	    usart_hw[idx].is_apb2 ? &RCC->APB2ENR : &RCC->APB1ENR;

	if (enable) {
		SET_BIT(*enr, usart_hw[idx].rcc_bit);
		(void)*enr; /* read-back: clock start-up delay */
	}
	else {
		CLEAR_BIT(*enr, usart_hw[idx].rcc_bit);
	}
	return USART_OK;
}

USART_status_t USART_init(USART_handle_t* h)
{
	if (h == NULL) {
		return USART_ERR_NULL_PTR;
	}
	const int32_t idx = usart_port_index(h->port);
	if (idx < 0) {
		return USART_ERR_INVALID_PORT;
	}

	USART_status_t status = usart_validate_config(&h->cfg);
	if (status != USART_OK) {
		return status;
	}

	const uint32_t pclk_hz =
	    usart_hw[idx].is_apb2 ? RCC_get_pclk2_hz() : RCC_get_pclk1_hz();
	uint32_t brr = 0U;
	status =
	    usart_calc_brr(pclk_hz, h->cfg.baud_hz, h->cfg.oversampling, &brr);
	if (status != USART_OK) {
		return status;
	}

	/* All checks passed; safe to touch hardware. */
	(void)USART_peri_clk_control(h->port, true);

	/* Disable USART and mask all interrupts before reconfiguring. */
	h->port->CR1 = 0U;
	h->port->CR2 = usart_build_cr2(&h->cfg);
	h->port->CR3 = usart_build_cr3(&h->cfg);
	h->port->BRR = brr;
	h->port->CR1 = usart_build_cr1(&h->cfg);

	/* Reset runtime state so an unzeroed handle starts clean. */
	h->tx_ring = (USART_ring_t){0};
	h->rx_ring = (USART_ring_t){0};
	h->tx_buf = NULL;
	h->rx_buf = NULL;
	h->tx_len = 0U;
	h->rx_len = 0U;
	h->tx_mode = USART_XFER_IDLE;
	h->rx_mode = USART_XFER_IDLE;
	h->cb = NULL;
	h->ctx = NULL;

	return USART_OK;
}

/* ---- De-initialisation ----------------------------------------------- */

USART_status_t USART_deinit(USART_TypeDef* port)
{
	const int32_t idx = usart_port_index(port);
	if (idx < 0) {
		return USART_ERR_INVALID_PORT;
	}

	volatile uint32_t* const rstr =
	    usart_hw[idx].is_apb2 ? &RCC->APB2RSTR : &RCC->APB1RSTR;
	volatile uint32_t* const enr =
	    usart_hw[idx].is_apb2 ? &RCC->APB2ENR : &RCC->APB1ENR;

	SET_BIT(*rstr, usart_hw[idx].rcc_bit);
	CLEAR_BIT(*rstr, usart_hw[idx].rcc_bit);
	CLEAR_BIT(*enr, usart_hw[idx].rcc_bit);

	return USART_OK;
}

USART_status_t USART_peri_control(USART_TypeDef* port, bool enable)
{
	if (usart_port_index(port) < 0) {
		return USART_ERR_INVALID_PORT;
	}

	if (enable) {
		SET_BIT(port->CR1, USART_CR1_UE_POS);
	}
	else {
		CLEAR_BIT(port->CR1, USART_CR1_UE_POS);
	}

	return USART_OK;
}

/* ---- Ring-buffer I/O ------------------------------------------------- */

USART_status_t USART_ring_attach(USART_handle_t* h, uint8_t* tx_buf,
                                 uint16_t tx_size, uint8_t* rx_buf,
                                 uint16_t rx_size)
{
	if (h == NULL) {
		return USART_ERR_NULL_PTR;
	}
	if (usart_port_index(h->port) < 0) {
		return USART_ERR_INVALID_PORT;
	}
	if (!usart_ring_args_valid(tx_buf, tx_size) ||
	    !usart_ring_args_valid(rx_buf, rx_size)) {
		return USART_ERR_INVALID_BUFFER;
	}
	if (h->tx_mode == USART_XFER_ONESHOT ||
	    h->rx_mode == USART_XFER_ONESHOT) {
		return USART_ERR_BUSY;
	}

	/* Mask TXEIE and RXNEIE while swapping ring pointers so the ISR
	 * cannot observe half-updated state. */
	CLEAR_BIT(h->port->CR1, USART_CR1_TXEIE_POS);
	CLEAR_BIT(h->port->CR1, USART_CR1_RXNEIE_POS);

	h->tx_ring.buf = tx_buf;
	h->tx_ring.size = tx_size;
	h->tx_ring.head = 0U;
	h->tx_ring.tail = 0U;
	h->tx_mode = USART_XFER_IDLE;

	h->rx_ring.buf = rx_buf;
	h->rx_ring.size = rx_size;
	h->rx_ring.head = 0U;
	h->rx_ring.tail = 0U;

	if (rx_buf != NULL && IS_BIT_SET(h->port->CR1, USART_CR1_RE_POS)) {
		h->rx_mode = USART_XFER_RING;
		SET_BIT(h->port->CR1, USART_CR1_RXNEIE_POS);
	}
	else {
		h->rx_mode = USART_XFER_IDLE;
	}

	return USART_OK;
}

uint32_t USART_write(USART_handle_t* h, const uint8_t* data, uint32_t len)
{
	if (h == NULL || data == NULL || len == 0U) {
		return 0U;
	}
	if (usart_port_index(h->port) < 0) {
		return 0U;
	}
	if (h->tx_ring.buf == NULL || h->tx_ring.size < 2U) {
		return 0U;
	}
	if (h->tx_mode == USART_XFER_ONESHOT ||
	    !IS_BIT_SET(h->port->CR1, USART_CR1_TE_POS)) {
		return 0U;
	}

	USART_ring_t* const tb = &h->tx_ring;
	uint32_t written = 0U;

	while (written < len) {
		const uint16_t next = usart_ring_next(tb->head, tb->size);
		if (next == tb->tail) {
			break; /* ring full */
		}
		tb->buf[tb->head] = data[written++];
		tb->head = next;
	}

	if (written > 0U) {
		h->tx_mode = USART_XFER_RING;
		SET_BIT(h->port->CR1, USART_CR1_TXEIE_POS);
	}

	return written;
}

uint32_t USART_read(USART_handle_t* h, uint8_t* out, uint32_t len)
{
	if (h == NULL || out == NULL || len == 0U) {
		return 0U;
	}
	if (h->rx_ring.buf == NULL || h->rx_ring.size < 2U) {
		return 0U;
	}
	if (h->rx_mode == USART_XFER_ONESHOT) {
		return 0U;
	}

	USART_ring_t* const rb = &h->rx_ring;
	uint32_t count = 0U;

	while (count < len && rb->tail != rb->head) {
		out[count++] = rb->buf[rb->tail];
		rb->tail = usart_ring_next(rb->tail, rb->size);
	}

	return count;
}

bool USART_read_byte(USART_handle_t* h, uint8_t* out)
{
	return USART_read(h, out, 1U) == 1U;
}

/* ---- Polling I/O ----------------------------------------------------- */

USART_status_t USART_write_polling(USART_handle_t* h, const uint8_t* tx_buf,
                                   uint32_t len, uint32_t timeout_ms)
{
	if (h == NULL || tx_buf == NULL) {
		return USART_ERR_NULL_PTR;
	}
	if (usart_port_index(h->port) < 0) {
		return USART_ERR_INVALID_PORT;
	}
	if (!IS_BIT_SET(h->port->CR1, USART_CR1_UE_POS)) {
		return USART_ERR_NOT_ENABLED;
	}
	if (!IS_BIT_SET(h->port->CR1, USART_CR1_TE_POS)) {
		return USART_ERR_TX_NOT_ENABLED;
	}
	if (h->tx_mode != USART_XFER_IDLE) {
		return USART_ERR_BUSY;
	}
	if (len == 0U) {
		return USART_OK;
	}

	const bool raw_9bit = usart_is_9bit_raw(&h->cfg);
	if (raw_9bit && (len & 1U) != 0U) {
		return USART_ERR_INVALID_BUFFER;
	}

	const uint32_t start_ms = SYSTIME_ms();
	uint32_t remaining = len;

	while (remaining > 0U) {
		if (!usart_wait_flag(h->port, USART_SR_TXE_POS, start_ms,
		                     timeout_ms)) {
			return USART_ERR_TIMEOUT;
		}

		if (raw_9bit) {
			const uint16_t word = usart_load_u16_le(tx_buf);
			h->port->DR = (uint32_t)(word & USART_DR_DATA_9BIT_MSK);
			tx_buf += 2U;
			remaining -= 2U;
		}
		else {
			h->port->DR = (uint32_t)(*tx_buf);
			tx_buf++;
			remaining--;
		}
	}

	/* Wait for the last frame to finish shifting out (RM0368 §19.3.2). */
	if (!usart_wait_flag(h->port, USART_SR_TC_POS, start_ms, timeout_ms)) {
		return USART_ERR_TIMEOUT;
	}

	return USART_OK;
}

USART_status_t USART_read_polling(USART_handle_t* h, uint8_t* rx_buf,
                                  uint32_t len, uint32_t timeout_ms)
{
	if (h == NULL || rx_buf == NULL) {
		return USART_ERR_NULL_PTR;
	}
	if (usart_port_index(h->port) < 0) {
		return USART_ERR_INVALID_PORT;
	}
	if (!IS_BIT_SET(h->port->CR1, USART_CR1_UE_POS)) {
		return USART_ERR_NOT_ENABLED;
	}
	if (!IS_BIT_SET(h->port->CR1, USART_CR1_RE_POS)) {
		return USART_ERR_RX_NOT_ENABLED;
	}
	if (h->rx_mode != USART_XFER_IDLE) {
		return USART_ERR_BUSY;
	}
	if (len == 0U) {
		return USART_OK;
	}

	const bool raw_9bit = usart_is_9bit_raw(&h->cfg);
	if (raw_9bit && (len & 1U) != 0U) {
		return USART_ERR_INVALID_BUFFER;
	}

	const bool mask_7bit = (h->cfg.word_len == USART_WORDLEN_8BITS &&
	                        h->cfg.parity != USART_PARITY_NONE);
	const uint32_t start_ms = SYSTIME_ms();
	uint32_t remaining = len;

	while (remaining > 0U) {
		if (!usart_wait_flag(h->port, USART_SR_RXNE_POS, start_ms,
		                     timeout_ms)) {
			return USART_ERR_TIMEOUT;
		}

		const uint32_t dr = h->port->DR;

		if (raw_9bit) {
			const uint16_t word =
			    (uint16_t)(dr & USART_DR_DATA_9BIT_MSK);
			usart_store_u16_le(rx_buf, word);
			rx_buf += 2U;
			remaining -= 2U;
		}
		else if (mask_7bit) {
			*rx_buf++ = (uint8_t)(dr & USART_DR_DATA_7BIT_MSK);
			remaining--;
		}
		else {
			*rx_buf++ = (uint8_t)(dr & USART_DR_DATA_8BIT_MSK);
			remaining--;
		}
	}

	return USART_OK;
}

/* ---- One-shot interrupt I/O ------------------------------------------ */

USART_status_t USART_write_it(USART_handle_t* h, const uint8_t* tx_buf,
                              uint32_t len)
{
	if (h == NULL || tx_buf == NULL) {
		return USART_ERR_NULL_PTR;
	}
	if (usart_port_index(h->port) < 0) {
		return USART_ERR_INVALID_PORT;
	}
	if (!IS_BIT_SET(h->port->CR1, USART_CR1_UE_POS)) {
		return USART_ERR_NOT_ENABLED;
	}
	if (!IS_BIT_SET(h->port->CR1, USART_CR1_TE_POS)) {
		return USART_ERR_TX_NOT_ENABLED;
	}
	if (h->tx_mode != USART_XFER_IDLE) {
		return USART_ERR_BUSY;
	}
	if (len == 0U) {
		return USART_OK;
	}
	if (usart_is_9bit_raw(&h->cfg) && (len & 1U) != 0U) {
		return USART_ERR_INVALID_BUFFER;
	}

	h->tx_buf = tx_buf;
	h->tx_len = len;
	h->tx_mode = USART_XFER_ONESHOT;

	/* Arm TXEIE only; TCIE is armed by the TXE ISR after the last frame is
	 * written to DR so a pre-existing TC=1 does not trigger a spurious ISR. */
	SET_BIT(h->port->CR1, USART_CR1_TXEIE_POS);

	return USART_OK;
}

USART_status_t USART_read_it(USART_handle_t* h, uint8_t* rx_buf, uint32_t len)
{
	if (h == NULL || rx_buf == NULL) {
		return USART_ERR_NULL_PTR;
	}
	if (usart_port_index(h->port) < 0) {
		return USART_ERR_INVALID_PORT;
	}
	if (!IS_BIT_SET(h->port->CR1, USART_CR1_UE_POS)) {
		return USART_ERR_NOT_ENABLED;
	}
	if (!IS_BIT_SET(h->port->CR1, USART_CR1_RE_POS)) {
		return USART_ERR_RX_NOT_ENABLED;
	}
	if (h->rx_mode != USART_XFER_IDLE) {
		return USART_ERR_BUSY;
	}
	if (len == 0U) {
		return USART_OK;
	}
	if (usart_is_9bit_raw(&h->cfg) && (len & 1U) != 0U) {
		return USART_ERR_INVALID_BUFFER;
	}

	h->rx_buf = rx_buf;
	h->rx_len = len;
	h->rx_mode = USART_XFER_ONESHOT;

	SET_BIT(h->port->CR1, USART_CR1_RXNEIE_POS);

	return USART_OK;
}

/* ---- Status, callbacks and IRQ handling ------------------------------ */

bool USART_get_flag(const USART_TypeDef* port, USART_flag_t flag)
{
	if (usart_port_index(port) < 0) {
		return false;
	}
	if (!usart_in_range((uint32_t)flag, USART_FLAG_CTS)) {
		return false;
	}
	return IS_BIT_SET(port->SR, (uint32_t)flag) != 0U;
}

USART_status_t USART_set_callback(USART_handle_t* h, USART_callback_t cb,
                                  void* ctx)
{
	if (h == NULL) {
		return USART_ERR_NULL_PTR;
	}

	/* Clear cb before swapping ctx so an ISR never pairs old cb with new ctx. */
	h->cb = NULL;
	h->ctx = ctx;
	h->cb = cb;
	return USART_OK;
}

void USART_irq_handler(USART_handle_t* h)
{
	if (h == NULL || usart_port_index(h->port) < 0) {
		return;
	}

	/* Snapshot status and enables once so SR-then-DR clears don't hide
	 * latched error flags and a newly-armed TCIE isn't served early. */
	const uint32_t sr = h->port->SR;
	const uint32_t cr1 = h->port->CR1;
	const uint32_t cr3 = h->port->CR3;

	bool dr_read = false;

	if (IS_BIT_SET(cr1, USART_CR1_RXNEIE_POS)) {
		if ((sr & USART_SR_RXNE_MSK) != 0U) {
			usart_isr_rxne(h, sr);
			dr_read = true;
		}
		else if ((sr & USART_SR_ORE_MSK) != 0U) {
			/* ORE with RXNE=0 still fires RXNEIE (RM0368 §19.3.3);
			 * dummy DR read clears ORE and prevents an IRQ storm. */
			(void)h->port->DR;
			dr_read = true;
			usart_notify(h, USART_EVENT_ERR_ORE);
		}
	}

	if (IS_BIT_SET(cr1, USART_CR1_TXEIE_POS) &&
	    (sr & USART_SR_TXE_MSK) != 0U) {
		usart_isr_txe(h);
	}

	if (IS_BIT_SET(cr1, USART_CR1_TCIE_POS) &&
	    (sr & USART_SR_TC_MSK) != 0U) {
		usart_isr_tc(h);
	}

	if (IS_BIT_SET(cr1, USART_CR1_IDLEIE_POS) &&
	    (sr & USART_SR_IDLE_MSK) != 0U) {
		if (!dr_read) {
			(void)h->port->DR; /* SR-then-DR clears IDLE */
		}
		usart_notify(h, USART_EVENT_IDLE);
	}

	if (IS_BIT_SET(cr3, USART_CR3_CTSE_POS) &&
	    IS_BIT_SET(cr3, USART_CR3_CTSIE_POS) &&
	    (sr & USART_SR_CTS_MSK) != 0U) {
		usart_clear_sr_rc_w0(h->port, USART_SR_CTS_MSK);
		usart_notify(h, USART_EVENT_CTS);
	}
}
