#ifndef STM32F401XX_USART_DRIVER_H
#define STM32F401XX_USART_DRIVER_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f401xx.h"

/**
 * @file stm32f401xx_USART_driver.h
 * @brief USART driver for the STM32F401xD/xE (USART1, USART2, USART6).
 *
 * Supports three transfer models:
 * - **Ring-buffered async I/O (default):** Non-blocking stream TX/RX backed by
 *   caller-supplied buffers (::USART_ring_attach, ::USART_write, ::USART_read).
 * - **One-shot interrupt I/O (explicit):** Zero-copy pointer/length transfers
 *   (::USART_write_it, ::USART_read_it) that fire a callback on completion.
 * - **Polling I/O:** Blocking transfers bounded by a millisecond timeout via
 *   SYSTIME (::USART_write_polling, ::USART_read_polling).
 *
 * The driver does not configure GPIO pins (AF7 for USART1/2, AF8 for USART6)
 * or touch the NVIC: enable and prioritise the USART IRQ in application code
 * and forward the ISR to ::USART_irq_handler. DMA and synchronous modes are
 * not supported.
 */

/**
 * @defgroup usart_driver USART driver
 * @brief Asynchronous serial communication for USART1, USART2, and USART6.
 * @{
 */

/** @name Common baud rates (convenience constants, not a whitelist)
 *  Any baud rate achievable with the active APB clock and ::USART_oversampling_t
 *  is accepted by ::USART_init (e.g. 100000 for SBUS, 420000 for CRSF).
 *  @{ */
#define USART_BAUD_9600    9600U    /**< 9.6 kbps.    */
#define USART_BAUD_19200   19200U   /**< 19.2 kbps.   */
#define USART_BAUD_38400   38400U   /**< 38.4 kbps.   */
#define USART_BAUD_57600   57600U   /**< 57.6 kbps.   */
#define USART_BAUD_115200  115200U  /**< 115.2 kbps.  */
#define USART_BAUD_230400  230400U  /**< 230.4 kbps.  */
#define USART_BAUD_460800  460800U  /**< 460.8 kbps.  */
#define USART_BAUD_921600  921600U  /**< 921.6 kbps.  */
/** @} */

/** Transfer direction enabled in USART_CR1 (RE/TE). */
typedef enum {
    USART_MODE_TX   = 0U, /**< Transmitter only.           */
    USART_MODE_RX   = 1U, /**< Receiver only.              */
    USART_MODE_TXRX = 2U  /**< Full-duplex TX and RX.      */
} USART_mode_t;

/** Parity control (USART_CR1 PCE/PS). 0 is disabled so zero-init is safe. */
typedef enum {
    USART_PARITY_NONE = 0U, /**< No parity bit.  */
    USART_PARITY_EVEN = 1U, /**< Even parity.    */
    USART_PARITY_ODD  = 2U  /**< Odd parity.     */
} USART_parity_t;

/** Frame data word length. Values equal the USART_CR1 M bit encoding. */
typedef enum {
    USART_WORDLEN_8BITS = 0U, /**< 8-bit frame (7-bit data + parity if PCE=1). */
    USART_WORDLEN_9BITS = 1U  /**< 9-bit frame (8-bit data + parity if PCE=1). */
} USART_wordlen_t;

/** Stop bit count. Values equal the USART_CR2 STOP[1:0] encoding (RM0368 §19.6.5). */
typedef enum {
    USART_STOPBITS_1   = 0U, /**< 1 stop bit (00).   */
    USART_STOPBITS_0_5 = 1U, /**< 0.5 stop bit (01). */
    USART_STOPBITS_2   = 2U, /**< 2 stop bits (10).  */
    USART_STOPBITS_1_5 = 3U  /**< 1.5 stop bits (11). */
} USART_stopbits_t;

/** Hardware flow control (USART_CR3 CTSE/RTSE). */
typedef enum {
    USART_FLOW_NONE    = 0U, /**< No hardware flow control. */
    USART_FLOW_CTS     = 1U, /**< CTS enabled.              */
    USART_FLOW_RTS     = 2U, /**< RTS enabled.              */
    USART_FLOW_CTS_RTS = 3U  /**< Both CTS and RTS enabled. */
} USART_flowctrl_t;

/** Receiver oversampling factor. Values equal the USART_CR1 OVER8 bit. */
typedef enum {
    USART_OVERSAMPLING_16 = 0U, /**< 16x oversampling: higher noise tolerance, max PCLK/16. */
    USART_OVERSAMPLING_8  = 1U  /**< 8x oversampling: doubles max baud rate to PCLK/8.      */
} USART_oversampling_t;

/** Hardware status flags. Values equal USART_SR bit positions (RM0368 §19.6.1). */
typedef enum {
    USART_FLAG_PE   = 0U, /**< Parity error.                       */
    USART_FLAG_FE   = 1U, /**< Framing error.                      */
    USART_FLAG_NF   = 2U, /**< Noise detected flag.                */
    USART_FLAG_ORE  = 3U, /**< Overrun error.                      */
    USART_FLAG_IDLE = 4U, /**< Idle line detected.                 */
    USART_FLAG_RXNE = 5U, /**< Read data register not empty.       */
    USART_FLAG_TC   = 6U, /**< Transmission complete.              */
    USART_FLAG_TXE  = 7U, /**< Transmit data register empty.       */
    USART_FLAG_LBD  = 8U, /**< LIN break detection flag.           */
    USART_FLAG_CTS  = 9U  /**< CTS line toggle flag.               */
} USART_flag_t;

/** Events delivered to the registered ::USART_callback_t from ISR context. */
typedef enum {
    USART_EVENT_TX_CMPLT = 0U, /**< One-shot TX transfer completed (TC).         */
    USART_EVENT_RX_CMPLT = 1U, /**< One-shot RX transfer completed.              */
    USART_EVENT_IDLE     = 2U, /**< Idle line detected.                          */
    USART_EVENT_CTS      = 3U, /**< CTS input toggled.                           */
    USART_EVENT_ERR_PE   = 4U, /**< Parity error on received frame.              */
    USART_EVENT_ERR_FE   = 5U, /**< Framing error (missing/invalid stop bit).    */
    USART_EVENT_ERR_NF   = 6U, /**< Noise detected on received frame.            */
    USART_EVENT_ERR_ORE  = 7U  /**< Overrun error (unread data overwritten).     */
} USART_event_t;

/** Active per-direction async transfer model (internal handle state). */
typedef enum {
    USART_XFER_IDLE    = 0U, /**< No async transfer active.                    */
    USART_XFER_RING    = 1U, /**< Ring-buffer stream mode active.              */
    USART_XFER_ONESHOT = 2U  /**< Explicit one-shot pointer/length IT active.  */
} USART_xfer_mode_t;

/** Result of a USART driver call. 0 means success; all errors are non-zero. */
typedef enum {
    USART_OK                       = 0,  /**< Success.                                    */
    USART_ERR_NULL_PTR             = 1,  /**< A required pointer argument was NULL.       */
    USART_ERR_INVALID_PORT         = 2,  /**< Port is not USART1, USART2, or USART6.      */
    USART_ERR_INVALID_MODE         = 3,  /**< Mode is not a ::USART_mode_t value.         */
    USART_ERR_INVALID_STOP_BITS    = 4,  /**< Stop bits out of range.                     */
    USART_ERR_INVALID_WORD_LENGTH  = 5,  /**< Word length out of range.                   */
    USART_ERR_INVALID_PARITY       = 6,  /**< Parity setting out of range.                */
    USART_ERR_INVALID_FLOW_CTRL    = 7,  /**< Hardware flow control out of range.         */
    USART_ERR_INVALID_OVERSAMPLING = 8,  /**< Oversampling setting out of range.          */
    USART_ERR_INVALID_BAUD_RATE    = 9,  /**< Baud is 0 or unachievable at current PCLK.  */
    USART_ERR_INVALID_BUFFER       = 10, /**< Ring buffer size < 2 or NULL with size > 0. */
    USART_ERR_NOT_ENABLED          = 11, /**< Peripheral UE bit is not set.               */
    USART_ERR_TX_NOT_ENABLED       = 12, /**< Transmitter TE bit is not set.              */
    USART_ERR_RX_NOT_ENABLED       = 13, /**< Receiver RE bit is not set.                 */
    USART_ERR_TIMEOUT              = 14, /**< Polling transfer exceeded timeout_ms.       */
    USART_ERR_BUSY                 = 15  /**< Direction is busy in another async mode.    */
} USART_status_t;

/* Forward declaration for callback typedef. */
typedef struct USART_handle_s USART_handle_t;

/**
 * Asynchronous event callback, invoked from ::USART_irq_handler (ISR context).
 * @param[in] h    USART handle that raised the event.
 * @param[in] ev   Event or error code.
 * @param[in] ctx  Pointer given to ::USART_set_callback; may be NULL.
 */
typedef void (*USART_callback_t)(USART_handle_t *h, USART_event_t ev, void *ctx);

/**
 * Caller-backed circular byte buffer for default async TX/RX.
 * Effective capacity is @c size - 1 bytes (one slot distinguishes full from empty).
 * @note Treated as single-producer / single-consumer between main context and ISR.
 */
typedef struct {
    uint8_t          *buf;  /**< Caller-supplied storage; NULL if unused. */
    uint16_t          size; /**< Storage length in bytes (must be >= 2 if buf != NULL). */
    volatile uint16_t head; /**< Write index (updated by producer).       */
    volatile uint16_t tail; /**< Read index (updated by consumer).        */
} USART_ring_t;

/** Peripheral configuration applied by ::USART_init. */
typedef struct {
    USART_mode_t         mode;         /**< TX, RX, or TXRX.               */
    uint32_t             baud_hz;      /**< Target baud rate in bits/s.    */
    USART_stopbits_t     stop_bits;    /**< Stop bit count.                */
    USART_wordlen_t      word_len;     /**< 8-bit or 9-bit frame.          */
    USART_parity_t       parity;       /**< Parity mode.                   */
    USART_flowctrl_t     flow_ctrl;    /**< Hardware flow control.         */
    USART_oversampling_t oversampling; /**< 16x (default) or 8x sampling.  */
} USART_config_t;

/**
 * Runtime handle for one USART instance.
 *
 * Caller populates @c port and @c cfg before calling ::USART_init, and
 * optionally attaches ring buffers via ::USART_ring_attach. All other fields
 * are managed by the driver and must not be modified directly.
 */
struct USART_handle_s {
    USART_TypeDef            *port;     /**< Peripheral base (USART1, USART2, USART6). */
    USART_config_t            cfg;      /**< Active peripheral configuration.          */

    /* Default async ring-buffer state (caller-supplied backing storage). */
    USART_ring_t              tx_ring;  /**< TX ring buffer (optional).                */
    USART_ring_t              rx_ring;  /**< RX ring buffer (optional).                */

    /* Explicit one-shot interrupt transfer state. */
    const uint8_t            *tx_buf;   /**< Current one-shot TX pointer.              */
    uint8_t                  *rx_buf;   /**< Current one-shot RX pointer.              */
    volatile uint32_t         tx_len;   /**< Remaining one-shot TX bytes.              */
    volatile uint32_t         rx_len;   /**< Remaining one-shot RX bytes.              */

    /* Per-direction mutual exclusion between ring and one-shot modes. */
    volatile USART_xfer_mode_t tx_mode; /**< Active TX async mode.                     */
    volatile USART_xfer_mode_t rx_mode; /**< Active RX async mode.                     */

    /* Event callback (invoked from ISR). */
    volatile USART_callback_t cb;       /**< Event callback, or NULL.                  */
    void *volatile            ctx;      /**< User context passed to @c cb.             */
};

/** @name Clock and initialisation
 *  @{ */

/**
 * @brief Enable or disable the APB clock of a USART peripheral.
 * @param[in] port    USART1, USART2, or USART6.
 * @param[in] enable  true to enable, false to disable.
 * @retval USART_OK
 * @retval USART_ERR_INVALID_PORT  @p port is NULL or not a valid USART.
 */
USART_status_t USART_peri_clk_control(USART_TypeDef *port, bool enable);

/**
 * @brief Validate @p h->cfg, enable the APB clock, and configure the USART.
 *
 * All parameters (including baud-rate achievability against the current APB1/APB2
 * clock from RCC) are validated before any peripheral register is modified.
 * Resets internal transfer state and ring indices. Leaves UE cleared; call
 * ::USART_peri_control to enable the peripheral when ready.
 *
 * @param[in,out] h  Handle with @c port and @c cfg populated.
 * @retval USART_OK
 * @retval USART_ERR_NULL_PTR             @p h is NULL.
 * @retval USART_ERR_INVALID_PORT         @p h->port is invalid.
 * @retval USART_ERR_INVALID_MODE         Invalid mode.
 * @retval USART_ERR_INVALID_STOP_BITS    Invalid stop-bit setting.
 * @retval USART_ERR_INVALID_WORD_LENGTH  Invalid word length.
 * @retval USART_ERR_INVALID_PARITY       Invalid parity setting.
 * @retval USART_ERR_INVALID_FLOW_CTRL    Invalid flow control setting.
 * @retval USART_ERR_INVALID_OVERSAMPLING Invalid oversampling setting.
 * @retval USART_ERR_INVALID_BAUD_RATE    @c baud_hz is 0 or out of BRR range.
 * @pre GPIO pins for TX/RX (and CTS/RTS if used) are configured as AF by the caller.
 */
USART_status_t USART_init(USART_handle_t *h);

/**
 * @brief Reset the USART peripheral through RCC and gate its APB clock.
 * @param[in] port  USART1, USART2, or USART6.
 * @retval USART_OK
 * @retval USART_ERR_INVALID_PORT  @p port is NULL or invalid.
 */
USART_status_t USART_deinit(USART_TypeDef *port);

/**
 * @brief Enable or disable the USART peripheral (CR1.UE).
 * @param[in] port    USART1, USART2, or USART6.
 * @param[in] enable  true to enable (UE=1), false to disable (UE=0).
 * @retval USART_OK
 * @retval USART_ERR_INVALID_PORT  @p port is NULL or invalid.
 */
USART_status_t USART_peri_control(USART_TypeDef *port, bool enable);
/** @} */

/** @name Ring-buffer I/O (default async stream API)
 *  Non-blocking byte-stream API backed by caller-supplied buffers.
 *  @{ */

/**
 * @brief Attach caller-supplied TX and/or RX ring buffers to @p h.
 *
 * Pass @c NULL and @c 0 for a direction you do not want ring-buffered.
 * When an RX ring buffer is attached and RX is enabled, RXNEIE is enabled so
 * incoming bytes are captured automatically in ::USART_irq_handler.
 *
 * @param[in,out] h        Initialised handle.
 * @param[in]     tx_buf   TX storage, or NULL if TX ring is unused.
 * @param[in]     tx_size  Size of @p tx_buf in bytes (>= 2 if @p tx_buf != NULL).
 * @param[in]     rx_buf   RX storage, or NULL if RX ring is unused.
 * @param[in]     rx_size  Size of @p rx_buf in bytes (>= 2 if @p rx_buf != NULL).
 * @retval USART_OK
 * @retval USART_ERR_NULL_PTR       @p h is NULL.
 * @retval USART_ERR_INVALID_BUFFER A non-NULL buffer has size < 2, or NULL has size > 0.
 * @retval USART_ERR_BUSY           A one-shot transfer is currently active.
 * @pre Call before starting transfers (or while idle). Ring-buffer mode supports
 *      8-bit data frames (8N1 or 9-bit with parity enabled).
 */
USART_status_t USART_ring_attach(USART_handle_t *h,
                                 uint8_t *tx_buf, uint16_t tx_size,
                                 uint8_t *rx_buf, uint16_t rx_size);

/**
 * @brief Enqueue up to @p len bytes into the TX ring buffer and arm TXEIE.
 *
 * Returns immediately with the number of bytes accepted (may be less than
 * @p len if the ring buffer is full, or 0 if TX is busy in one-shot mode or
 * no TX ring is attached).
 *
 * @param[in,out] h     Handle with an attached TX ring buffer.
 * @param[in]     data  Bytes to transmit.
 * @param[in]     len   Number of bytes to enqueue.
 * @return Number of bytes written to the TX ring buffer (0..@p len).
 */
uint32_t USART_write(USART_handle_t *h, const uint8_t *data, uint32_t len);

/**
 * @brief Drain up to @p len bytes from the RX ring buffer.
 * @param[in,out] h    Handle with an attached RX ring buffer.
 * @param[out]    out  Destination buffer.
 * @param[in]     len  Maximum number of bytes to read.
 * @return Number of bytes read (0..@p len).
 */
uint32_t USART_read(USART_handle_t *h, uint8_t *out, uint32_t len);

/**
 * @brief Pop a single byte from the RX ring buffer.
 * @param[in,out] h    Handle with an attached RX ring buffer.
 * @param[out]    out  Destination for the received byte.
 * @return true if a byte was read, false if the buffer is empty or invalid.
 */
bool USART_read_byte(USART_handle_t *h, uint8_t *out);
/** @} */

/** @name Polling I/O (blocking, SYSTIME timeout)
 *  @warning For 9-bit word length with parity disabled (::USART_WORDLEN_9BITS
 *           and ::USART_PARITY_NONE), buffers are accessed as @c uint16_t
 *           arrays: the caller MUST ensure 2-byte alignment and pass @p len
 *           in BYTES (must be even).
 *  @{ */

/**
 * @brief Transmit @p len bytes synchronously, waiting for TXE and final TC.
 * @param[in] h           Initialised handle with UE and TE enabled.
 * @param[in] tx_buf      Data to transmit.
 * @param[in] len         Length in bytes (0 returns ::USART_OK immediately).
 * @param[in] timeout_ms  Maximum wait time in milliseconds via SYSTIME.
 * @retval USART_OK
 * @retval USART_ERR_NULL_PTR        @p h or @p tx_buf is NULL.
 * @retval USART_ERR_INVALID_PORT    @p h->port is invalid.
 * @retval USART_ERR_NOT_ENABLED     UE is not set.
 * @retval USART_ERR_TX_NOT_ENABLED  TE is not set.
 * @retval USART_ERR_BUSY            Async TX transfer is in progress.
 * @retval USART_ERR_TIMEOUT         Transfer did not finish within @p timeout_ms.
 * @pre SYSTIME is initialised and running when @p timeout_ms > 0.
 */
USART_status_t USART_write_polling(USART_handle_t *h, const uint8_t *tx_buf,
                                   uint32_t len, uint32_t timeout_ms);

/**
 * @brief Receive @p len bytes synchronously, waiting for RXNE on each frame.
 * @param[in]  h           Initialised handle with UE and RE enabled.
 * @param[out] rx_buf      Destination buffer.
 * @param[in]  len         Length in bytes (0 returns ::USART_OK immediately).
 * @param[in]  timeout_ms  Maximum wait time in milliseconds via SYSTIME.
 * @retval USART_OK
 * @retval USART_ERR_NULL_PTR        @p h or @p rx_buf is NULL.
 * @retval USART_ERR_INVALID_PORT    @p h->port is invalid.
 * @retval USART_ERR_NOT_ENABLED     UE is not set.
 * @retval USART_ERR_RX_NOT_ENABLED  RE is not set.
 * @retval USART_ERR_BUSY            Async RX transfer is in progress.
 * @retval USART_ERR_TIMEOUT         Transfer did not finish within @p timeout_ms.
 * @pre SYSTIME is initialised and running when @p timeout_ms > 0.
 */
USART_status_t USART_read_polling(USART_handle_t *h, uint8_t *rx_buf,
                                  uint32_t len, uint32_t timeout_ms);
/** @} */

/** @name One-shot interrupt I/O (explicit zero-copy API)
 *  @warning The caller buffer must remain valid until ::USART_EVENT_TX_CMPLT
 *           or ::USART_EVENT_RX_CMPLT is delivered to the callback.
 *           For 9-bit frames with parity disabled, buffers must be 16-bit
 *           aligned and @p len must be an even byte count.
 *  @{ */

/**
 * @brief Start a non-blocking one-shot TX transfer from @p tx_buf.
 * @param[in,out] h       Initialised handle with UE and TE enabled.
 * @param[in]     tx_buf  Source buffer (must stay valid until TX complete).
 * @param[in]     len     Length in bytes.
 * @retval USART_OK
 * @retval USART_ERR_NULL_PTR        @p h or @p tx_buf is NULL.
 * @retval USART_ERR_INVALID_PORT    @p h->port is invalid.
 * @retval USART_ERR_NOT_ENABLED     UE is not set.
 * @retval USART_ERR_TX_NOT_ENABLED  TE is not set.
 * @retval USART_ERR_BUSY            TX ring buffer is draining or one-shot TX is active.
 */
USART_status_t USART_write_it(USART_handle_t *h, const uint8_t *tx_buf, uint32_t len);

/**
 * @brief Start a non-blocking one-shot RX transfer into @p rx_buf.
 * @param[in,out] h       Initialised handle with UE and RE enabled.
 * @param[out]    rx_buf  Destination buffer (must stay valid until RX complete).
 * @param[in]     len     Length in bytes.
 * @retval USART_OK
 * @retval USART_ERR_NULL_PTR        @p h or @p rx_buf is NULL.
 * @retval USART_ERR_INVALID_PORT    @p h->port is invalid.
 * @retval USART_ERR_NOT_ENABLED     UE is not set.
 * @retval USART_ERR_RX_NOT_ENABLED  RE is not set.
 * @retval USART_ERR_BUSY            RX ring buffer is active or one-shot RX is active.
 */
USART_status_t USART_read_it(USART_handle_t *h, uint8_t *rx_buf, uint32_t len);
/** @} */

/** @name Status, callbacks and IRQ handling
 *  @{ */

/**
 * @brief Read a hardware status flag from USART_SR.
 * @param[in] port  Valid USART peripheral with its APB clock enabled.
 * @param[in] flag  Flag to test.
 * @return true if the flag is set, false otherwise.
 */
bool USART_get_flag(const USART_TypeDef *port, USART_flag_t flag);

/**
 * @brief Register or remove the asynchronous event callback for @p h.
 * @param[in,out] h    Handle.
 * @param[in]     cb   Callback function, or NULL to unregister.
 * @param[in]     ctx  User context pointer passed to @p cb; may be NULL.
 * @retval USART_OK
 * @retval USART_ERR_NULL_PTR  @p h is NULL.
 */
USART_status_t USART_set_callback(USART_handle_t *h, USART_callback_t cb, void *ctx);

/**
 * @brief Handle all enabled USART interrupts for @p h. Call from the ISR.
 *
 * Example:
 * @code
 * void USART2_IRQHandler(void) { USART_irq_handler(&usart2_handle); }
 * @endcode
 *
 * @param[in,out] h  Handle for the interrupting USART instance.
 * @pre The corresponding USART IRQ is enabled and prioritised in the NVIC by the caller.
 */
void USART_irq_handler(USART_handle_t *h);
/** @} */

_Static_assert(USART_WORDLEN_8BITS == 0U && USART_WORDLEN_9BITS == 1U, "CR1.M encoding");
_Static_assert(USART_OVERSAMPLING_16 == 0U && USART_OVERSAMPLING_8 == 1U, "CR1.OVER8 encoding");
_Static_assert(USART_STOPBITS_1 == 0U && USART_STOPBITS_0_5 == 1U &&
               USART_STOPBITS_2 == 2U && USART_STOPBITS_1_5 == 3U, "CR2.STOP encoding");
_Static_assert(USART_FLAG_PE == 0U && USART_FLAG_CTS == 9U, "SR flag bit positions");

/** @} */ /* end of usart_driver */

#endif 
