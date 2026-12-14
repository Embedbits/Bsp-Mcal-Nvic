# NVIC MCAL Module

This repository provides the **NVIC (Nested Vectored Interrupt Controller)** MCAL module for STM32 microcontrollers.  
The module is designed to be **branch-specific**, where each branch represents one STM32 family (e.g. L4, F4, U5).  
Switching between branches allows developers to use the same interface across families.

---

## Module Overview

The NVIC MCAL module provides an abstraction layer for configuring and handling interrupts on STM32 MCUs.  
It exposes a unified API for all supported families to:

- Initialize / deinitialize NVIC configuration
- Register and manage interrupt handlers
- Configure priorities
- Control pending and active states
- Support both peripheral interrupts and core system interrupts
- Provide default handler management

---

## Public API

### Module Information
```c
nvic_ModuleVersion_t Nvic_Get_ModuleVersion(void);
```

### Initialization
```c
void Nvic_Init(void);
void Nvic_Deinit(void);
void Nvic_Task(void);
```

### Stack Pointer Access
```c
uint32_t Nvic_Get_StackPointerAddr(void);
```

### Default Handler
```c
nvic_RequestState_t Nvic_Set_DefaultHandler(nvic_IsrCallback_t defaultHandler);
```

### Peripheral IRQ Handling
```c
nvic_RequestState_t Nvic_Set_PeriphIrq_Handler (nvic_PeriphIrqList_t irqId, const nvic_IsrCallback_t irqHandler);
nvic_RequestState_t Nvic_Get_PeriphIrq_Handler (nvic_PeriphIrqList_t irqId, nvic_IsrCallback_t *irqHandler);

nvic_RequestState_t Nvic_Set_PeriphIrq_Prio    (nvic_PeriphIrqList_t irqId, nvic_IrqPrio_t irqPrio);
nvic_RequestState_t Nvic_Get_PeriphIrq_Prio    (nvic_PeriphIrqList_t irqId, nvic_IrqPrio_t *irqPrio);

nvic_RequestState_t Nvic_Set_PeriphIrq_Active  (nvic_PeriphIrqList_t irqId);
nvic_RequestState_t Nvic_Set_PeriphIrq_Inactive(nvic_PeriphIrqList_t irqId);

nvic_RequestState_t Nvic_Set_PeriphIrq_Pending (nvic_PeriphIrqList_t irqId, nvic_IrqFlag_t irqFlag);
nvic_RequestState_t Nvic_Get_PeriphIrq_Pending (nvic_PeriphIrqList_t irqId, nvic_IrqFlag_t *irqFlag);
```

### Core IRQ Handling
```c
nvic_RequestState_t Nvic_Set_CoreIrq_Handler(nvic_CoreIrqList_t irqId, const nvic_IsrCallback_t irqHandler);
nvic_RequestState_t Nvic_Get_CoreIrq_Handler(nvic_CoreIrqList_t irqId, nvic_IsrCallback_t *irqHandler);

nvic_RequestState_t Nvic_Set_CoreIrq_Prio   (nvic_CoreIrqList_t irqId, nvic_IrqPrio_t irqPrio);
nvic_RequestState_t Nvic_Get_CoreIrq_Prio   (nvic_CoreIrqList_t irqId, nvic_IrqPrio_t *irqPrio);
```

---

## Branch Strategy

- Each **branch** corresponds to a **specific STM32 family** (e.g. `STM32L4`, `STM32F4`, `STM32U5`).
- The **public API remains consistent** across branches.
- Only the **low-level implementation differs**, ensuring portability of higher layers.

---

## STM32C0 (Cortex-M0+) Specifics

- **Priorities:** 2 implemented bits (0 - 3, `NVIC_PRIO_BITS`), no priority grouping - all bits are pre-emption priority. NVIC `IP` and SCB `SHP` registers are accessed by 32-bit words only (4 priority fields per word); setters write only the field of the interrupt.
- **Core exceptions:** Reset, NMI, HardFault, SVCall, PendSV, SysTick. Exceptions 4 - 10, 12 and 13 are reserved (no MemManage, BusFault, UsageFault, DebugMonitor - faults escalate to HardFault). Configurable priority: SVCall, PendSV, SysTick.
- **Peripheral interrupts:** list generated from the CMSIS device headers per line (26 - 33 lines, IRQn 0 - 31). Shared positions are named per device: `RCC` / `RCC_CRS` (STM32C071), `DMAMUX1` / `DMAMUX1_DMA1_CH4_5` (STM32C051, C071) / `DMAMUX1_DMA1_CH4_5_6_7` (STM32C091, C092).
- **No FPU:** `Nvic_Set_FpuActive()` has no effect (kept for the common interface, called by StartUp); floating point is done by the software library.
- **No fault status registers:** `Nvic_Get_FaultStatus()` returns `NVIC_REQUEST_ERROR`.
- **RAM vector table:** up to 16 + 32 vectors (192 bytes), aligned to 256 bytes by the linker script, VTOR is present on STM32C0.

---

## Usage Example

```c
// Example: Setting up IRQ handler for a peripheral
Nvic_Set_PeriphIrq_Handler(UART1_IRQn, MyUartHandler);
Nvic_Set_PeriphIrq_Prio(UART1_IRQn, NVIC_PRIORITY_HIGH);
Nvic_Set_PeriphIrq_Active(UART1_IRQn);
```

---

## 🛠 CMake Integration

1. Include `Nvic_Lib` in your CMake library.
2. Include `Nvic_Port.h` in your project.
3. Link against the Nvic module implementation files.
4. Configure the module as needed for your hardware.

---

## License

This project is licensed under the **Creative Commons Attribution–NonCommercial 4.0 International (CC BY-NC 4.0)**.

You are free to use, modify, and share this work for **non-commercial purposes**, provided appropriate credit is given.

See [LICENSE.md](LICENSE.md) for full terms or visit [creativecommons.org/licenses/by-nc/4.0](https://creativecommons.org/licenses/by-nc/4.0/).

---

## Authors

- **Mr.Nobody** — [embedbits.com](https://embedbits.com)

Contributions are welcome! Please open a pull request.

---

## 🌐 Useful Links

- [STM32CubeIDE](https://www.st.com/en/development-tools/stm32cubeide.html)
- [Azure DevOps](https://azure.microsoft.com/en-us/services/devops/)
- [Embedbits Github](https://github.com/Embedbits)
- [CC BY-NC 4.0 License](https://creativecommons.org/licenses/by-nc/4.0/)
