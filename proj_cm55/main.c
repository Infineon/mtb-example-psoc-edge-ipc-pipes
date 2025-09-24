/*******************************************************************************
* File Name        : main.c
*
* Description      : This source file contains the main routine for CM55 CPU
*
* Related Document : See README.md
*
********************************************************************************
* Copyright 2025, Cypress Semiconductor Corporation (an Infineon company) or
* an affiliate of Cypress Semiconductor Corporation.  All rights reserved.
*
* This software, including source code, documentation and related
* materials ("Software") is owned by Cypress Semiconductor Corporation
* or one of its affiliates ("Cypress") and is protected by and subject to
* worldwide patent protection (United States and foreign),
* United States copyright laws and international treaty provisions.
* Therefore, you may use this Software only as provided in the license
* agreement accompanying the software package from which you
* obtained this Software ("EULA").
* If no EULA applies, Cypress hereby grants you a personal, non-exclusive,
* non-transferable license to copy, modify, and compile the Software
* source code solely for use in connection with Cypress's
* integrated circuit products.  Any reproduction, modification, translation,
* compilation, or representation of this Software except as specified
* above is prohibited without the express written permission of Cypress.
*
* Disclaimer: THIS SOFTWARE IS PROVIDED AS-IS, WITH NO WARRANTY OF ANY KIND,
* EXPRESS OR IMPLIED, INCLUDING, BUT NOT LIMITED TO, NONINFRINGEMENT, IMPLIED
* WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE. Cypress
* reserves the right to make changes to the Software without notice. Cypress
* does not assume any liability arising out of the application or use of the
* Software or any product or circuit described in the Software. Cypress does
* not authorize its products for use in any products where a malfunction or
* failure of the Cypress product may reasonably be expected to result in
* significant property damage, injury or death ("High Risk Product"). By
* including Cypress's product in a High Risk Product, the manufacturer
* of such system or application assumes all risk of such use and in doing
* so agrees to indemnify Cypress against all liability.
*******************************************************************************/

/*******************************************************************************
* Header Files
*******************************************************************************/
#include "ipc_communication.h"
#include "retarget_io_init.h"

/*******************************************************************************
* Macros
*******************************************************************************/
#define CM55_APP_DELAY_MS           (50U)
#define RESET_VAL                   (0U)
#define BTN_DEBOUNCE_DELAY          (200U)
#define BTN_INT_PRIORITY            (7U)

/*******************************************************************************
* Global Variable(s)
*******************************************************************************/
static bool cm55_pipe2_msg_received = false;

CY_SECTION_SHAREDMEM static ipc_msg_t cm55_msg_data;

static volatile uint32_t msg_val = RESET_VAL;

static bool button_flag = false;
static bool button_pressed = true;

typedef enum
{
    BUTTON_START,
    BUTTON_STOP,
} en_button_status_t;

static en_button_status_t button_status = BUTTON_STOP;


/*******************************************************************************
* Function Name: cm33_msg_callback
********************************************************************************
* Summary:
*  Callback function called when endpoint-2 (CM55) has received a message
*
* Parameters:
*  msg_data: Message data received throuig IPC
*
* Return :
*  void
*
*******************************************************************************/
void cm55_msg_callback(uint32_t * msgData)
{
    ipc_msg_t *ipc_recv_msg;

    if (msgData != NULL)
    {
        /* Cast the message received to the IPC structure */
        ipc_recv_msg = (ipc_msg_t *) msgData;

        /* Extract the command to be processed in the main loop */
        msg_val = ipc_recv_msg->value;
    }

    cm55_pipe2_msg_received = true;
}


/*******************************************************************************
* Function Name: gpio_isr_handler
********************************************************************************
* Summary:
*  Interrupt serive routine for CYBSP_USER_BTN_PORT.
*  This function checks which user button was presssed and sets the
*  button_status flag.
*
* Parameter:
*  void
*
* Return:
*  void
*
*******************************************************************************/
void gpio_isr_handler(void)
{
    /* Check if USER_BTN1 was pressed */
    if(1UL == Cy_GPIO_GetInterruptStatus(CYBSP_USER_BTN_PORT, CYBSP_USER_BTN_PIN))
    {
        button_flag = true;

        /* Clear the USER_BTN1 interrupt */
        Cy_GPIO_ClearInterrupt(CYBSP_USER_BTN_PORT, CYBSP_USER_BTN_PIN);
    }

    /* USER_BTN2 pin is present on the same GPIO port as USER_BTN1 pin */
    /* This cause the ISR to execute even when USER_BTN2 is pressed accidentally */
    /* To handle such scenarios we clear the interrupt */
    
    /* Check if USER_BTN2 was pressed */
    if(1UL == Cy_GPIO_GetInterruptStatus(CYBSP_USER_BTN2_PORT, CYBSP_USER_BTN2_PIN))
    {
        /* Clear the USER_BTN2 interrupt */
        Cy_GPIO_ClearInterrupt(CYBSP_USER_BTN2_PORT, CYBSP_USER_BTN2_PIN);
    }
}


/*******************************************************************************
* Function Name: main
********************************************************************************
* Summary:
* This is the main function for CM55 application. 
* 
* This function...
* 1. Initializes retarget-io middleware used for printing logs over UART.
* 2. Initializes IPC Pipe for CM55 CPU (Endpoint-2)
* 3. Sends IPC message commands to CM33 CPU to start/stop
*    generating random numbers.
* 4. Prints random number received from IPC pipe over UART terminal.
* 
* Parameters:
*  void
*
* Return:
*  int
*
*******************************************************************************/
int main(void)
{
    cy_rslt_t result;
    cy_en_ipc_pipe_status_t pipeStatus;
    cy_en_sysint_status_t int_status;
    cy_en_syspm_status_t syspm_status;

    cy_stc_sysint_t gpio_int_config =
    {
        .intrSrc = ioss_interrupts_gpio_8_IRQn,
        .intrPriority = BTN_INT_PRIORITY,
    };

    /* Initialize the device and board peripherals */
    result = cybsp_init();

    /* Board init failed. Stop program execution */
    if (CY_RSLT_SUCCESS != result)
    {
        handle_app_error();
    }

    /* Enable global interrupts */
    __enable_irq();

    /* Initialize retarget-io middleware */
    init_retarget_io();

        /* \x1b[2J\x1b[;H - ANSI ESC sequence for clear screen */
    printf("\x1b[2J\x1b[;H");

    printf("****************** "
           "PSOC Edge MCU: IPC Pipes "
           "****************** \r\n\n");

    printf("<Press the USER BTN1 once to start random number generation, press again to stop>\r\n");

    int_status = Cy_SysInt_Init(&gpio_int_config, gpio_isr_handler);
    if(CY_SYSINT_SUCCESS != int_status)
    {
        printf("Interrupt initialization failed \r\n");
    }

    NVIC_EnableIRQ(gpio_int_config.intrSrc);

    /* Setup IPC communication for CM55*/
    cm55_ipc_communication_setup();

    Cy_SysLib_Delay(CM55_APP_DELAY_MS);

    /* Register a callback function to handle events on the CM55 IPC pipe */
    pipeStatus = Cy_IPC_Pipe_RegisterCallback(CM55_IPC_PIPE_EP_ADDR, &cm55_msg_callback,
                                                      (uint32_t)CM55_IPC_PIPE_CLIENT_ID);

    if(CY_IPC_PIPE_SUCCESS != pipeStatus)
    {
        handle_app_error();
    }

    cm55_msg_data.client_id = CM33_IPC_PIPE_CLIENT_ID;
    cm55_msg_data.intr_mask = CY_IPC_CYPIPE_INTR_MASK_EP2;
    cm55_msg_data.cmd = IPC_CMD_INIT;
    cm55_msg_data.value = RESET_VAL;

    pipeStatus = Cy_IPC_Pipe_SendMessage(CM33_IPC_PIPE_EP_ADDR, 
                                         CM55_IPC_PIPE_EP_ADDR, 
                                         (void *) &cm55_msg_data, RESET_VAL);
    Cy_SysLib_Delay(CM55_APP_DELAY_MS);

    button_flag = false;
    button_pressed = false;

    for (;;)
    {
        /* Put the CPU to Sleep */
        syspm_status = Cy_SysPm_CpuEnterSleep(CY_SYSPM_WAIT_FOR_INTERRUPT);
        if(CY_SYSPM_SUCCESS != syspm_status)
        {
            handle_app_error();
        }

        if(button_flag)
        {
            Cy_SysLib_Delay(BTN_DEBOUNCE_DELAY);

            if(BUTTON_STOP == button_status)
            {
                button_status = BUTTON_START;
            }

            else
            {
                button_status = BUTTON_STOP;
            }

            button_flag = false;
            button_pressed = true;
        }

        /* Check for button status (START/STOP) */
        if (BUTTON_STOP == button_status)
        {
            if (button_pressed)
            {
                cm55_msg_data.client_id = CM33_IPC_PIPE_CLIENT_ID;
                cm55_msg_data.intr_mask = CY_IPC_CYPIPE_INTR_MASK_EP2;
                cm55_msg_data.cmd = IPC_CMD_STOP;
                cm55_msg_data.value = RESET_VAL;

                pipeStatus = Cy_IPC_Pipe_SendMessage(CM33_IPC_PIPE_EP_ADDR, \
                                                     CM55_IPC_PIPE_EP_ADDR, \
                                                     (void *) &cm55_msg_data, RESET_VAL);

                button_pressed = false;
                printf("<---Stop--->\n\r");

            }
        }

        else if (BUTTON_START == button_status)
        {
            if (button_pressed)
            {
                button_pressed = false;
                printf("<---Start--->\n\r");

                cm55_msg_data.client_id = CM33_IPC_PIPE_CLIENT_ID;
                cm55_msg_data.intr_mask = CY_IPC_CYPIPE_INTR_MASK_EP2;
                cm55_msg_data.cmd = IPC_CMD_START;
                cm55_msg_data.value = RESET_VAL;

                pipeStatus = Cy_IPC_Pipe_SendMessage(CM33_IPC_PIPE_EP_ADDR, \
                                                     CM55_IPC_PIPE_EP_ADDR, \
                                                     (void *) &cm55_msg_data, RESET_VAL);
            }

            if(cm55_pipe2_msg_received)
            {
                printf("0x%.8x\n\r", (unsigned int) msg_val);

                cm55_pipe2_msg_received = false;
            }
        }

        Cy_SysLib_Delay(CM55_APP_DELAY_MS);
    }
}

/* [] END OF FILE */