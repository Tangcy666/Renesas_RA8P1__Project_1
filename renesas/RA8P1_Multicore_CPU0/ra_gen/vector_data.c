/* generated vector source file - do not edit */
#include "bsp_api.h"
/* Do not build these data structures if no interrupts are currently allocated because IAR will have build errors. */
#if VECTOR_DATA_IRQ_COUNT > 0
        BSP_DONT_REMOVE const fsp_vector_t g_vector_table[BSP_ICU_VECTOR_NUM_ENTRIES] BSP_PLACE_IN_SECTION(BSP_SECTION_APPLICATION_VECTORS) =
        {
                        [0] = ceu_isr, /* CEU CEUI (CEU interrupt) */
            [1] = iic_master_rxi_isr, /* IIC0 RXI (Receive data full) */
            [2] = iic_master_txi_isr, /* IIC0 TXI (Transmit data empty) */
            [3] = iic_master_tei_isr, /* IIC0 TEI (Transmit end) */
            [4] = iic_master_eri_isr, /* IIC0 ERI (Transfer error) */
            [5] = ssi_rxi_isr, /* SSI1 RXI (Receive data full/Transmit data empty) */
            [6] = ssi_int_isr, /* SSI1 INT (Error interrupt) */
            [7] = gpt_counter_overflow_isr, /* GPT0 COUNTER OVERFLOW (Overflow) */
            [8] = gpt_counter_overflow_isr, /* GPT1 COUNTER OVERFLOW (Overflow) */
            [9] = sci_b_spi_tei_isr, /* SCI0 TEI (Transmit end) */
            [10] = sci_b_spi_eri_isr, /* SCI0 ERI (Receive error) */
            [11] = dmac_int_isr, /* DMAC0 INT (DMAC0 transfer end) */
            [12] = dmac_int_isr, /* DMAC1 INT (DMAC1 transfer end) */
            [13] = rm_ethosu_isr, /* NPU IRQ (NPU IRQ) */
            [14] = sci_b_uart_rxi_isr, /* SCI1 RXI (Receive data full) */
            [15] = sci_b_uart_txi_isr, /* SCI1 TXI (Transmit data empty) */
            [16] = sci_b_uart_tei_isr, /* SCI1 TEI (Transmit end) */
            [17] = sci_b_uart_eri_isr, /* SCI1 ERI (Receive error) */
            [18] = ipc_isr, /* IPC IRQ1 (CPU Mutual Interrupt 1) */
        };
        #if BSP_FEATURE_ICU_HAS_IELSR
        const bsp_interrupt_event_t g_interrupt_event_link_select[BSP_ICU_VECTOR_NUM_ENTRIES] =
        {
            [0] = BSP_PRV_VECT_ENUM(EVENT_CEU_CEUI,GROUP0), /* CEU CEUI (CEU interrupt) */
            [1] = BSP_PRV_VECT_ENUM(EVENT_IIC0_RXI,GROUP1), /* IIC0 RXI (Receive data full) */
            [2] = BSP_PRV_VECT_ENUM(EVENT_IIC0_TXI,GROUP2), /* IIC0 TXI (Transmit data empty) */
            [3] = BSP_PRV_VECT_ENUM(EVENT_IIC0_TEI,GROUP3), /* IIC0 TEI (Transmit end) */
            [4] = BSP_PRV_VECT_ENUM(EVENT_IIC0_ERI,GROUP4), /* IIC0 ERI (Transfer error) */
            [5] = BSP_PRV_VECT_ENUM(EVENT_SSI1_RXI,GROUP5), /* SSI1 RXI (Receive data full/Transmit data empty) */
            [6] = BSP_PRV_VECT_ENUM(EVENT_SSI1_INT,GROUP6), /* SSI1 INT (Error interrupt) */
            [7] = BSP_PRV_VECT_ENUM(EVENT_GPT0_COUNTER_OVERFLOW,GROUP7), /* GPT0 COUNTER OVERFLOW (Overflow) */
            [8] = BSP_PRV_VECT_ENUM(EVENT_GPT1_COUNTER_OVERFLOW,GROUP0), /* GPT1 COUNTER OVERFLOW (Overflow) */
            [9] = BSP_PRV_VECT_ENUM(EVENT_SCI0_TEI,GROUP1), /* SCI0 TEI (Transmit end) */
            [10] = BSP_PRV_VECT_ENUM(EVENT_SCI0_ERI,GROUP2), /* SCI0 ERI (Receive error) */
            [11] = BSP_PRV_VECT_ENUM(EVENT_DMAC0_INT,GROUP3), /* DMAC0 INT (DMAC0 transfer end) */
            [12] = BSP_PRV_VECT_ENUM(EVENT_DMAC1_INT,GROUP4), /* DMAC1 INT (DMAC1 transfer end) */
            [13] = BSP_PRV_VECT_ENUM(EVENT_NPU_IRQ,GROUP5), /* NPU IRQ (NPU IRQ) */
            [14] = BSP_PRV_VECT_ENUM(EVENT_SCI1_RXI,GROUP6), /* SCI1 RXI (Receive data full) */
            [15] = BSP_PRV_VECT_ENUM(EVENT_SCI1_TXI,GROUP7), /* SCI1 TXI (Transmit data empty) */
            [16] = BSP_PRV_VECT_ENUM(EVENT_SCI1_TEI,GROUP0), /* SCI1 TEI (Transmit end) */
            [17] = BSP_PRV_VECT_ENUM(EVENT_SCI1_ERI,GROUP1), /* SCI1 ERI (Receive error) */
            [18] = BSP_PRV_VECT_ENUM(EVENT_IPC_IRQ1,GROUP2), /* IPC IRQ1 (CPU Mutual Interrupt 1) */
        };
        #endif
        #endif
