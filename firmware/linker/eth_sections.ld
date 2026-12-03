/* ===========================================================================
 * ETH DMA sections for STM32H747 CM7 (STM32CubeIDE / arm-none-eabi-gcc)
 *
 * Add  INCLUDE "<path>/eth_sections.ld"  (or paste this block) INSIDE the SECTIONS { ... } of your CM7 linker script
 * (e.g. STM32H747XIHX_FLASH.ld), right after the .bss / ._user_heap_stack
 * sections. Your MEMORY block must contain RAM_D2 (0x30000000, 288K) —
 * the CubeIDE-generated script already has it.
 *
 *  0x30040000 .. 0x300400FF : DMA descriptors (MPU region 15, Device)
 *  0x30040100 .. 0x30047FFF : RX zero-copy pbuf pool (MPU region 14, non-cacheable)
 *  0x30020000 .. 0x3003FFFF : lwIP heap via LWIP_RAM_HEAP_POINTER (MPU region 13)
 *                             -> nothing else may be linked there
 * ========================================================================= */

  .eth_dma (NOLOAD) :
  {
    . = ABSOLUTE(0x30040000);
    _eth_desc_start = .;
    *(.RxDecripSection)
    *(.TxDecripSection)
    _eth_desc_end = .;

    . = ABSOLUTE(0x30040100);
    _eth_rxpool_start = .;
    *(.Rx_PoolSection)
    _eth_rxpool_end = .;
  } >RAM_D2

  ASSERT(_eth_desc_end   <= 0x30040100, "ETH descriptors exceed the 256 B MPU device region - reduce ETH_RX/TX_DESC_CNT")
  ASSERT(_eth_rxpool_end <= 0x30048000, "ETH RX pool exceeds D2 SRAM3 (32 KB) - reduce ETH_RX_BUFFER_CNT")
