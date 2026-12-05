/* generated vector header file - do not edit */
#ifndef VECTOR_DATA_H
#define VECTOR_DATA_H
#ifdef __cplusplus
        extern "C" {
        #endif
/* Number of interrupts allocated */
#ifndef VECTOR_DATA_IRQ_COUNT
#define VECTOR_DATA_IRQ_COUNT    (19)
#endif
/* ISR prototypes */
void ceu_isr(void);
void iic_master_rxi_isr(void);
void iic_master_txi_isr(void);
void iic_master_tei_isr(void);
void iic_master_eri_isr(void);
void ssi_rxi_isr(void);
void ssi_int_isr(void);
void gpt_counter_overflow_isr(void);
void sci_b_spi_tei_isr(void);
void sci_b_spi_eri_isr(void);
void dmac_int_isr(void);
void rm_ethosu_isr(void);
void sci_b_uart_rxi_isr(void);
void sci_b_uart_txi_isr(void);
void sci_b_uart_tei_isr(void);
void sci_b_uart_eri_isr(void);
void ipc_isr(void);

/* Vector table allocations */
#define VECTOR_NUMBER_CEU_CEUI ((IRQn_Type) 0) /* CEU CEUI (CEU interrupt) */
#define CEU_CEUI_IRQn          ((IRQn_Type) 0) /* CEU CEUI (CEU interrupt) */
#define VECTOR_NUMBER_IIC0_RXI ((IRQn_Type) 1) /* IIC0 RXI (Receive data full) */
#define IIC0_RXI_IRQn          ((IRQn_Type) 1) /* IIC0 RXI (Receive data full) */
#define VECTOR_NUMBER_IIC0_TXI ((IRQn_Type) 2) /* IIC0 TXI (Transmit data empty) */
#define IIC0_TXI_IRQn          ((IRQn_Type) 2) /* IIC0 TXI (Transmit data empty) */
#define VECTOR_NUMBER_IIC0_TEI ((IRQn_Type) 3) /* IIC0 TEI (Transmit end) */
#define IIC0_TEI_IRQn          ((IRQn_Type) 3) /* IIC0 TEI (Transmit end) */
#define VECTOR_NUMBER_IIC0_ERI ((IRQn_Type) 4) /* IIC0 ERI (Transfer error) */
#define IIC0_ERI_IRQn          ((IRQn_Type) 4) /* IIC0 ERI (Transfer error) */
#define VECTOR_NUMBER_SSI1_RXI ((IRQn_Type) 5) /* SSI1 RXI (Receive data full/Transmit data empty) */
#define SSI1_RXI_IRQn          ((IRQn_Type) 5) /* SSI1 RXI (Receive data full/Transmit data empty) */
#define VECTOR_NUMBER_SSI1_INT ((IRQn_Type) 6) /* SSI1 INT (Error interrupt) */
#define SSI1_INT_IRQn          ((IRQn_Type) 6) /* SSI1 INT (Error interrupt) */
#define VECTOR_NUMBER_GPT0_COUNTER_OVERFLOW ((IRQn_Type) 7) /* GPT0 COUNTER OVERFLOW (Overflow) */
#define GPT0_COUNTER_OVERFLOW_IRQn          ((IRQn_Type) 7) /* GPT0 COUNTER OVERFLOW (Overflow) */
#define VECTOR_NUMBER_GPT1_COUNTER_OVERFLOW ((IRQn_Type) 8) /* GPT1 COUNTER OVERFLOW (Overflow) */
#define GPT1_COUNTER_OVERFLOW_IRQn          ((IRQn_Type) 8) /* GPT1 COUNTER OVERFLOW (Overflow) */
#define VECTOR_NUMBER_SCI0_TEI ((IRQn_Type) 9) /* SCI0 TEI (Transmit end) */
#define SCI0_TEI_IRQn          ((IRQn_Type) 9) /* SCI0 TEI (Transmit end) */
#define VECTOR_NUMBER_SCI0_ERI ((IRQn_Type) 10) /* SCI0 ERI (Receive error) */
#define SCI0_ERI_IRQn          ((IRQn_Type) 10) /* SCI0 ERI (Receive error) */
#define VECTOR_NUMBER_DMAC0_INT ((IRQn_Type) 11) /* DMAC0 INT (DMAC0 transfer end) */
#define DMAC0_INT_IRQn          ((IRQn_Type) 11) /* DMAC0 INT (DMAC0 transfer end) */
#define VECTOR_NUMBER_DMAC1_INT ((IRQn_Type) 12) /* DMAC1 INT (DMAC1 transfer end) */
#define DMAC1_INT_IRQn          ((IRQn_Type) 12) /* DMAC1 INT (DMAC1 transfer end) */
#define VECTOR_NUMBER_NPU_IRQ ((IRQn_Type) 13) /* NPU IRQ (NPU IRQ) */
#define NPU_IRQ_IRQn          ((IRQn_Type) 13) /* NPU IRQ (NPU IRQ) */
#define VECTOR_NUMBER_SCI1_RXI ((IRQn_Type) 14) /* SCI1 RXI (Receive data full) */
#define SCI1_RXI_IRQn          ((IRQn_Type) 14) /* SCI1 RXI (Receive data full) */
#define VECTOR_NUMBER_SCI1_TXI ((IRQn_Type) 15) /* SCI1 TXI (Transmit data empty) */
#define SCI1_TXI_IRQn          ((IRQn_Type) 15) /* SCI1 TXI (Transmit data empty) */
#define VECTOR_NUMBER_SCI1_TEI ((IRQn_Type) 16) /* SCI1 TEI (Transmit end) */
#define SCI1_TEI_IRQn          ((IRQn_Type) 16) /* SCI1 TEI (Transmit end) */
#define VECTOR_NUMBER_SCI1_ERI ((IRQn_Type) 17) /* SCI1 ERI (Receive error) */
#define SCI1_ERI_IRQn          ((IRQn_Type) 17) /* SCI1 ERI (Receive error) */
#define VECTOR_NUMBER_IPC_IRQ1 ((IRQn_Type) 18) /* IPC IRQ1 (CPU Mutual Interrupt 1) */
#define IPC_IRQ1_IRQn          ((IRQn_Type) 18) /* IPC IRQ1 (CPU Mutual Interrupt 1) */
/* The number of entries required for the ICU vector table. */
#define BSP_ICU_VECTOR_NUM_ENTRIES (19)

#ifdef __cplusplus
        }
        #endif
#endif /* VECTOR_DATA_H */
