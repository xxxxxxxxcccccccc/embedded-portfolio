#include "uart_app.h"

#include <stdlib.h>
#include <string.h>

#include "balance_app.h"
#include "debug.h"
#include "mg513_app.h"
#include "mpu6050_app.h"
#include "scheduler.h"
#include "speed_pid_app.h"
#include "uart_driver.h"

#define UART_TEST_BAUDRATE 115200U
#define UART_BAUD_SCAN_MODE 0U
#define UART_BAUD_SCAN_HOLD_MS 1000U
#define UART_BAUD_SCAN_SEND_MS 100U
#define UART_RX_BUFFER_SIZE 32U
#define UART_CMD_BUFFER_SIZE 48U
#define UART_CMD_IDLE_TIMEOUT_MS 50U
#define UART_CURVE_PERIOD_MS 100U
#define UART_PID_PARAM_MAX 100.0f
#define UART_BALANCE_KP_MAX 100.0f
#define UART_BALANCE_KD_MAX 20.0f
#define UART_BALANCE_ZERO_MAX 60.0f
#define UART_BALANCE_SPEED_KP_MAX 20.0f
#define UART_BALANCE_SPEED_KI_MAX 2.0f
#define UART_BALANCE_TURN_MAX 150.0f
#define UART_BALANCE_TURN_KP_MAX 10.0f
#define UART_BALANCE_MOVE_MAX 10.0f

#define UART_REPORT_SPEED 0U
#define UART_REPORT_ENCODER 1U
#define UART_REPORT_ATTITUDE 2U
#define UART_REPORT_BALANCE 3U

static char uart_cmd_buffer[UART_CMD_BUFFER_SIZE];
static size_t uart_cmd_length;
static uint32_t uart_last_rx_ms;
static uint32_t uart_last_curve_ms;
static uint8_t uart_last_pid_fault;
static uint8_t uart_open_loop_mode;
static uint8_t uart_report_mode;
static int16_t uart_open_loop_left;
static int16_t uart_open_loop_right;

static void Uart_App_PrintCenti(int32_t value);

#if UART_BAUD_SCAN_MODE
static const uint32_t uart_baud_scan_table[] =
{
    9600U,
    19200U,
    38400U,
    57600U,
    115200U,
};

static uint8_t uart_baud_scan_index;
static uint32_t uart_baud_scan_last_switch_ms;
static uint32_t uart_baud_scan_last_send_ms;
#endif

static int16_t Uart_App_ParseSpeed(const char *text)
{
    long value = strtol(text, NULL, 10);

    if(value > 300L)
    {
        return 300;
    }

    if(value < -300L)
    {
        return -300;
    }

    return (int16_t)value;
}

static char *Uart_App_SkipSpaces(char *text)
{
    while((*text == ' ') || (*text == '\t'))
    {
        ++text;
    }

    return text;
}

static uint8_t Uart_App_ParseDecimalArg(char **text, float *value)
{
    char *cursor = Uart_App_SkipSpaces(*text);
    int32_t sign = 1;
    uint32_t integer_part = 0U;
    uint32_t fractional_part = 0U;
    uint32_t fractional_scale = 1U;
    uint8_t has_digit = 0U;

    if(*cursor == '-')
    {
        sign = -1;
        ++cursor;
    }
    else if(*cursor == '+')
    {
        ++cursor;
    }

    while((*cursor >= '0') && (*cursor <= '9'))
    {
        has_digit = 1U;
        integer_part = integer_part * 10U + (uint32_t)(*cursor - '0');
        ++cursor;
    }

    if(*cursor == '.')
    {
        ++cursor;
        while((*cursor >= '0') && (*cursor <= '9'))
        {
            has_digit = 1U;
            if(fractional_scale < 100000U)
            {
                fractional_part = fractional_part * 10U + (uint32_t)(*cursor - '0');
                fractional_scale *= 10U;
            }
            ++cursor;
        }
    }

    if(has_digit == 0U)
    {
        return 0U;
    }

    *value = (float)sign * ((float)integer_part + ((float)fractional_part / (float)fractional_scale));
    *text = cursor;
    return 1U;
}

static uint8_t Uart_App_CheckPidParam(float value)
{
    if(value < 0.0f)
    {
        return 0U;
    }

    if(value > UART_PID_PARAM_MAX)
    {
        return 0U;
    }

    return 1U;
}

static uint8_t Uart_App_CheckBalanceKp(float value)
{
    if(value > UART_BALANCE_KP_MAX)
    {
        return 0U;
    }

    if(value < -UART_BALANCE_KP_MAX)
    {
        return 0U;
    }

    return 1U;
}

static uint8_t Uart_App_CheckBalanceKd(float value)
{
    if(value > UART_BALANCE_KD_MAX)
    {
        return 0U;
    }

    if(value < -UART_BALANCE_KD_MAX)
    {
        return 0U;
    }

    return 1U;
}

static uint8_t Uart_App_CheckBalanceZero(float value)
{
    if(value > UART_BALANCE_ZERO_MAX)
    {
        return 0U;
    }

    if(value < -UART_BALANCE_ZERO_MAX)
    {
        return 0U;
    }

    return 1U;
}

static uint8_t Uart_App_CheckBalanceSpeedKp(float value)
{
    if(value > UART_BALANCE_SPEED_KP_MAX)
    {
        return 0U;
    }

    if(value < -UART_BALANCE_SPEED_KP_MAX)
    {
        return 0U;
    }

    return 1U;
}

static uint8_t Uart_App_CheckBalanceSpeedKi(float value)
{
    if(value > UART_BALANCE_SPEED_KI_MAX)
    {
        return 0U;
    }

    if(value < -UART_BALANCE_SPEED_KI_MAX)
    {
        return 0U;
    }

    return 1U;
}

static uint8_t Uart_App_CheckBalanceTurn(float value)
{
    if(value > UART_BALANCE_TURN_MAX)
    {
        return 0U;
    }

    if(value < -UART_BALANCE_TURN_MAX)
    {
        return 0U;
    }

    return 1U;
}

static uint8_t Uart_App_CheckBalanceTurnKp(float value)
{
    if(value > UART_BALANCE_TURN_KP_MAX)
    {
        return 0U;
    }

    if(value < -UART_BALANCE_TURN_KP_MAX)
    {
        return 0U;
    }

    return 1U;
}

static uint8_t Uart_App_CheckBalanceMove(float value)
{
    if(value > UART_BALANCE_MOVE_MAX)
    {
        return 0U;
    }

    if(value < -UART_BALANCE_MOVE_MAX)
    {
        return 0U;
    }

    return 1U;
}

static int16_t Uart_App_FloatToInt16(float value)
{
    if(value >= 0.0f)
    {
        return (int16_t)(value + 0.5f);
    }

    return (int16_t)(value - 0.5f);
}

static int32_t Uart_App_FloatToCenti(float value)
{
    if(value >= 0.0f)
    {
        return (int32_t)(value * 100.0f + 0.5f);
    }

    return (int32_t)(value * 100.0f - 0.5f);
}

static void Uart_App_PrintMilli(int32_t value)
{
    uint32_t abs_value;

    if(value < 0)
    {
        Uart_Driver_Printf("-");
        abs_value = (uint32_t)(-value);
    }
    else
    {
        abs_value = (uint32_t)value;
    }

    Uart_Driver_Printf("%lu.%03lu",
                       (unsigned long)(abs_value / 1000U),
                       (unsigned long)(abs_value % 1000U));
}

static void Uart_App_PrintPidParams(void)
{
    Uart_Driver_Printf("PID L kp=");
    Uart_App_PrintMilli(SpeedPid_App_GetLeftKpMilli());
    Uart_Driver_Printf(" ki=");
    Uart_App_PrintMilli(SpeedPid_App_GetLeftKiMilli());
    Uart_Driver_Printf(" kd=");
    Uart_App_PrintMilli(SpeedPid_App_GetLeftKdMilli());
    Uart_Driver_Printf("\r\n");

    Uart_Driver_Printf("PID R kp=");
    Uart_App_PrintMilli(SpeedPid_App_GetRightKpMilli());
    Uart_Driver_Printf(" ki=");
    Uart_App_PrintMilli(SpeedPid_App_GetRightKiMilli());
    Uart_Driver_Printf(" kd=");
    Uart_App_PrintMilli(SpeedPid_App_GetRightKdMilli());
    Uart_Driver_Printf("\r\n");
}

static void Uart_App_PrintBalanceParams(void)
{
    Uart_Driver_Printf("BALANCE kp=");
    Uart_App_PrintMilli(Balance_App_GetKpMilli());
    Uart_Driver_Printf(" kd=");
    Uart_App_PrintMilli(Balance_App_GetKdMilli());
    Uart_Driver_Printf(" zero_y=");
    Uart_App_PrintCenti(Balance_App_GetZeroCenti());
    Uart_Driver_Printf(" speed_kp=");
    Uart_App_PrintMilli(Balance_App_GetSpeedKpMilli());
    Uart_Driver_Printf(" speed_ki=");
    Uart_App_PrintMilli(Balance_App_GetSpeedKiMilli());
    Uart_Driver_Printf(" move=");
    Uart_App_PrintCenti(Balance_App_GetMoveTargetCenti());
    Uart_Driver_Printf(" turn_kp=");
    Uart_App_PrintMilli(Balance_App_GetTurnKpMilli());
    Uart_Driver_Printf(" turn_target=");
    Uart_App_PrintCenti(Balance_App_GetTurnTargetCenti());
    Uart_Driver_Printf(" turn_output=");
    Uart_App_PrintCenti(Balance_App_GetTurnOutputCenti());
    Uart_Driver_Printf(" output_limit=500\r\n");
}

static void Uart_App_HandlePidParamCommand(char *command)
{
    char *cursor = Uart_App_SkipSpaces(command + 1);
    char mode = *cursor;
    float kp;
    float ki;
    float kd;

    if((mode == '\0') || (mode == '?'))
    {
        Uart_App_PrintPidParams();
        return;
    }

    ++cursor;

    if((Uart_App_ParseDecimalArg(&cursor, &kp) == 0U) ||
       (Uart_App_ParseDecimalArg(&cursor, &ki) == 0U) ||
       (Uart_App_ParseDecimalArg(&cursor, &kd) == 0U))
    {
        Uart_Driver_Printf("ERR PID PARAM\r\n");
        return;
    }

    if((Uart_App_CheckPidParam(kp) == 0U) ||
       (Uart_App_CheckPidParam(ki) == 0U) ||
       (Uart_App_CheckPidParam(kd) == 0U))
    {
        Uart_Driver_Printf("ERR PID RANGE\r\n");
        return;
    }

    if((mode == 'L') || (mode == 'l'))
    {
        SpeedPid_App_SetLeftParams(kp, ki, kd);
        Uart_Driver_Printf("OK PID PARAM L\r\n");
        Uart_App_PrintPidParams();
        return;
    }

    if((mode == 'R') || (mode == 'r'))
    {
        SpeedPid_App_SetRightParams(kp, ki, kd);
        Uart_Driver_Printf("OK PID PARAM R\r\n");
        Uart_App_PrintPidParams();
        return;
    }

    if((mode == 'B') || (mode == 'b'))
    {
        SpeedPid_App_SetLeftParams(kp, ki, kd);
        SpeedPid_App_SetRightParams(kp, ki, kd);
        Uart_Driver_Printf("OK PID PARAM BOTH\r\n");
        Uart_App_PrintPidParams();
        return;
    }

    Uart_Driver_Printf("ERR PID CMD\r\n");
}

static void Uart_App_HandleBalanceCommand(char *command)
{
    char *cursor = Uart_App_SkipSpaces(command + 1);
    float kp;
    float kd = 0.0f;
    uint8_t use_current_params = 0U;

    if((*cursor == 'Z') || (*cursor == 'z'))
    {
        float zero_angle;
        ++cursor;
        cursor = Uart_App_SkipSpaces(cursor);

        if(*cursor == '?')
        {
            Uart_App_PrintBalanceParams();
            return;
        }

        if(*cursor == '\0')
        {
            if(Mpu6050_App_IsReady() == 0U)
            {
                Uart_Driver_Printf("ERR MPU NOT READY\r\n");
                return;
            }
            Balance_App_SetZeroCenti(Mpu6050_App_GetYAngleCenti());
        }
        else
        {
            if(Uart_App_ParseDecimalArg(&cursor, &zero_angle) == 0U)
            {
                Uart_Driver_Printf("ERR BALANCE ZERO\r\n");
                return;
            }

            if(Uart_App_CheckBalanceZero(zero_angle) == 0U)
            {
                Uart_Driver_Printf("ERR BALANCE ZERO RANGE\r\n");
                return;
            }

            Balance_App_SetZeroCenti(Uart_App_FloatToCenti(zero_angle));
        }

        Uart_Driver_Printf("OK BALANCE ZERO\r\n");
        Uart_App_PrintBalanceParams();
        return;
    }

    if((*cursor == 'V') || (*cursor == 'v'))
    {
        float speed_kp;
        float speed_ki;
        ++cursor;
        cursor = Uart_App_SkipSpaces(cursor);

        if((*cursor == '\0') || (*cursor == '?'))
        {
            Uart_App_PrintBalanceParams();
            return;
        }

        if((Uart_App_ParseDecimalArg(&cursor, &speed_kp) == 0U) ||
           (Uart_App_ParseDecimalArg(&cursor, &speed_ki) == 0U))
        {
            Uart_Driver_Printf("ERR BALANCE SPEED PARAM\r\n");
            return;
        }

        if((Uart_App_CheckBalanceSpeedKp(speed_kp) == 0U) ||
           (Uart_App_CheckBalanceSpeedKi(speed_ki) == 0U))
        {
            Uart_Driver_Printf("ERR BALANCE SPEED RANGE\r\n");
            return;
        }

        Balance_App_SetSpeedLoop(speed_kp, speed_ki);
        Balance_App_ResetPosition();
        Uart_Driver_Printf("OK BALANCE SPEED LOOP\r\n");
        Uart_App_PrintBalanceParams();
        return;
    }

    if((*cursor == 'T') || (*cursor == 't'))
    {
        float turn_output;
        ++cursor;

        if((*cursor == 'K') || (*cursor == 'k'))
        {
            float turn_kp;
            ++cursor;
            cursor = Uart_App_SkipSpaces(cursor);

            if((*cursor == '\0') || (*cursor == '?'))
            {
                Uart_App_PrintBalanceParams();
                return;
            }

            if(Uart_App_ParseDecimalArg(&cursor, &turn_kp) == 0U)
            {
                Uart_Driver_Printf("ERR BALANCE TURN KP PARAM\r\n");
                return;
            }

            if(Uart_App_CheckBalanceTurnKp(turn_kp) == 0U)
            {
                Uart_Driver_Printf("ERR BALANCE TURN KP RANGE\r\n");
                return;
            }

            Balance_App_SetTurnKp(turn_kp);
            Uart_Driver_Printf("OK BALANCE TURN KP\r\n");
            Uart_App_PrintBalanceParams();
            return;
        }

        cursor = Uart_App_SkipSpaces(cursor);

        if((*cursor == '\0') || (*cursor == '?'))
        {
            Uart_App_PrintBalanceParams();
            return;
        }

        if(Uart_App_ParseDecimalArg(&cursor, &turn_output) == 0U)
        {
            Uart_Driver_Printf("ERR BALANCE TURN PARAM\r\n");
            return;
        }

        if(Uart_App_CheckBalanceTurn(turn_output) == 0U)
        {
            Uart_Driver_Printf("ERR BALANCE TURN RANGE\r\n");
            return;
        }

        Balance_App_SetTurn(Uart_App_FloatToInt16(turn_output));
        Uart_Driver_Printf("OK BALANCE TURN RATE\r\n");
        Uart_App_PrintBalanceParams();
        return;
    }

    if((*cursor == 'F') || (*cursor == 'f'))
    {
        float move_target;
        ++cursor;
        cursor = Uart_App_SkipSpaces(cursor);

        if((*cursor == '\0') || (*cursor == '?'))
        {
            Uart_App_PrintBalanceParams();
            return;
        }

        if(Uart_App_ParseDecimalArg(&cursor, &move_target) == 0U)
        {
            Uart_Driver_Printf("ERR BALANCE MOVE PARAM\r\n");
            return;
        }

        if(Uart_App_CheckBalanceMove(move_target) == 0U)
        {
            Uart_Driver_Printf("ERR BALANCE MOVE RANGE\r\n");
            return;
        }

        Balance_App_SetMoveTarget(move_target);
        Uart_Driver_Printf("OK BALANCE MOVE\r\n");
        Uart_App_PrintBalanceParams();
        return;
    }

    if((*cursor == 'R') || (*cursor == 'r'))
    {
        Balance_App_ResetPosition();
        Uart_Driver_Printf("OK BALANCE SPEED INTEGRAL RESET\r\n");
        return;
    }

    if(*cursor == '?')
    {
        Uart_App_PrintBalanceParams();
        return;
    }

    if(*cursor == '\0')
    {
        use_current_params = 1U;
    }
    else
    {
        if(Uart_App_ParseDecimalArg(&cursor, &kp) == 0U)
        {
            Uart_Driver_Printf("ERR BALANCE PARAM\r\n");
            return;
        }

        if(Uart_App_CheckBalanceKp(kp) == 0U)
        {
            Uart_Driver_Printf("ERR BALANCE RANGE\r\n");
            return;
        }

        cursor = Uart_App_SkipSpaces(cursor);
        if(*cursor != '\0')
        {
            if(Uart_App_ParseDecimalArg(&cursor, &kd) == 0U)
            {
                Uart_Driver_Printf("ERR BALANCE PARAM\r\n");
                return;
            }
        }

        if(Uart_App_CheckBalanceKd(kd) == 0U)
        {
            Uart_Driver_Printf("ERR BALANCE RANGE\r\n");
            return;
        }
    }

    if(Mpu6050_App_IsReady() == 0U)
    {
        Uart_Driver_Printf("ERR MPU NOT READY\r\n");
        return;
    }

    SpeedPid_App_Stop();
    SpeedPid_App_SetEncoderDirectDebug(0U);
    if(use_current_params != 0U)
    {
        Balance_App_StartCurrent();
    }
    else
    {
        Balance_App_Start(kp, kd);
    }
    uart_last_pid_fault = 0U;
    uart_open_loop_mode = 0U;
    uart_report_mode = UART_REPORT_BALANCE;
    uart_open_loop_left = 0;
    uart_open_loop_right = 0;
    Uart_Driver_Printf("OK BALANCE TEST\r\n");
    Uart_Driver_Printf("CMD: B | B kp kd | B? | BV speed_kp speed_ki | BF speed | BT turn_rate | BTK turn_kp | BR | BZ angle | S stop\r\n");
    Uart_App_PrintBalanceParams();
}

static void Uart_App_HandleCommand(char *command)
{
    char *arg1;
    char *arg2;
    int16_t left_speed;
    int16_t right_speed;

    command = Uart_App_SkipSpaces(command);

    if((*command == 'S') || (*command == 's'))
    {
        Balance_App_Stop();
        SpeedPid_App_Stop();
        Mg513_App_Stop();
        uart_last_pid_fault = 0U;
        uart_open_loop_mode = 0U;
        uart_report_mode = UART_REPORT_SPEED;
        uart_open_loop_left = 0;
        uart_open_loop_right = 0;
        Uart_Driver_Printf("OK STOP\r\n");
        return;
    }

    if((*command == 'P') || (*command == 'p'))
    {
        Uart_App_HandlePidParamCommand(command);
        return;
    }

    if((*command == 'B') || (*command == 'b'))
    {
        Uart_App_HandleBalanceCommand(command);
        return;
    }

    if((*command == 'L') || (*command == 'l'))
    {
        arg1 = Uart_App_SkipSpaces(command + 1);
        left_speed = Uart_App_ParseSpeed(arg1);
        Balance_App_Stop();
        SpeedPid_App_SetTarget(left_speed, 0);
        uart_last_pid_fault = 0U;
        uart_open_loop_mode = 0U;
        uart_report_mode = UART_REPORT_SPEED;
        Uart_Driver_Printf("OK PID L:%d R:0\r\n", left_speed);
        return;
    }

    if((*command == 'R') || (*command == 'r'))
    {
        arg1 = Uart_App_SkipSpaces(command + 1);
        right_speed = Uart_App_ParseSpeed(arg1);
        Balance_App_Stop();
        SpeedPid_App_SetTarget(0, right_speed);
        uart_last_pid_fault = 0U;
        uart_open_loop_mode = 0U;
        uart_report_mode = UART_REPORT_SPEED;
        Uart_Driver_Printf("OK PID L:0 R:%d\r\n", right_speed);
        return;
    }

    if((*command == 'M') || (*command == 'm'))
    {
        arg1 = Uart_App_SkipSpaces(command + 1);
        left_speed = Uart_App_ParseSpeed(arg1);

        arg2 = arg1;
        while((*arg2 != '\0') && (*arg2 != ' ') && (*arg2 != '\t'))
        {
            ++arg2;
        }
        arg2 = Uart_App_SkipSpaces(arg2);
        right_speed = Uart_App_ParseSpeed(arg2);

        Balance_App_Stop();
        SpeedPid_App_SetTarget(left_speed, right_speed);
        uart_last_pid_fault = 0U;
        uart_open_loop_mode = 0U;
        uart_report_mode = UART_REPORT_SPEED;
        Uart_Driver_Printf("OK PID L:%d R:%d\r\n", left_speed, right_speed);
        return;
    }

    if((*command == 'O') || (*command == 'o'))
    {
        arg1 = Uart_App_SkipSpaces(command + 1);
        left_speed = Uart_App_ParseSpeed(arg1);

        arg2 = arg1;
        while((*arg2 != '\0') && (*arg2 != ' ') && (*arg2 != '\t'))
        {
            ++arg2;
        }
        arg2 = Uart_App_SkipSpaces(arg2);
        right_speed = Uart_App_ParseSpeed(arg2);

        Balance_App_Stop();
        SpeedPid_App_Stop();
        Mg513_App_SetTestSpeed(left_speed, right_speed);
        uart_last_pid_fault = 0U;
        uart_open_loop_mode = 1U;
        uart_report_mode = UART_REPORT_SPEED;
        uart_open_loop_left = left_speed;
        uart_open_loop_right = right_speed;
        Uart_Driver_Printf("OK OPEN L:%d R:%d\r\n", left_speed, right_speed);
        return;
    }

    if((*command == 'E') || (*command == 'e'))
    {
        Balance_App_Stop();
        SpeedPid_App_Stop();
        Mg513_App_Stop();
        SpeedPid_App_SetEncoderDirectDebug(1U);
        SpeedPid_App_ResetEncoderDebugCounter();
        uart_last_pid_fault = 0U;
        uart_open_loop_mode = 0U;
        uart_report_mode = UART_REPORT_ENCODER;
        uart_open_loop_left = 0;
        uart_open_loop_right = 0;
        Uart_Driver_Printf("OK ENCODER DEBUG\r\n");
        Uart_Driver_Printf("ENC FORMAT:L_cnt,L_pin,R_cnt,R_pin; pin bit0=A bit1=B\r\n");
        return;
    }

    if((*command == 'A') || (*command == 'a'))
    {
        Balance_App_Stop();
        SpeedPid_App_Stop();
        Mg513_App_Stop();
        SpeedPid_App_SetEncoderDirectDebug(0U);
        uart_last_pid_fault = 0U;
        uart_open_loop_mode = 0U;
        uart_report_mode = UART_REPORT_ATTITUDE;
        uart_open_loop_left = 0;
        uart_open_loop_right = 0;
        Uart_Driver_Printf("OK ATTITUDE DEBUG\r\n");
        Uart_Driver_Printf("MPU FORMAT:{mpu}x,y,z angle_x100\r\n");
        return;
    }

    Uart_Driver_Printf("ERR CMD\r\n");
}

static void Uart_App_PrintCenti(int32_t value)
{
    uint32_t abs_value;

    if(value < 0)
    {
        Uart_Driver_Printf("-");
        abs_value = (uint32_t)(-value);
    }
    else
    {
        abs_value = (uint32_t)value;
    }

    Uart_Driver_Printf("%lu.%02lu",
                       (unsigned long)(abs_value / 100U),
                       (unsigned long)(abs_value % 100U));
}

static void Uart_App_SendCurveLine(const char *label, int32_t target_centi, int32_t feedback_centi)
{
    Uart_Driver_Printf("{%s}", label);
    Uart_App_PrintCenti(target_centi);
    Uart_Driver_Printf(",");
    Uart_App_PrintCenti(feedback_centi);
    Uart_Driver_Printf("\r\n");
}

static void Uart_App_SendSpeedCurve(void)
{
    int32_t left_target_centi = SpeedPid_App_GetLeftTargetCenti();
    int32_t right_target_centi = SpeedPid_App_GetRightTargetCenti();

    if(uart_open_loop_mode != 0U)
    {
        left_target_centi = (int32_t)uart_open_loop_left * 100L;
        right_target_centi = (int32_t)uart_open_loop_right * 100L;
    }

    Uart_App_SendCurveLine("left_filtered",
                           left_target_centi,
                           SpeedPid_App_GetLeftFeedbackCenti());
    Uart_App_SendCurveLine("right_filtered",
                           right_target_centi,
                           SpeedPid_App_GetRightFeedbackCenti());
}

static void Uart_App_SendEncoderDebug(void)
{
    Uart_Driver_Printf("{encoder}%u,%u,%u,%u\r\n",
                       (unsigned int)SpeedPid_App_GetLeftEncoderRawCounter(),
                       (unsigned int)SpeedPid_App_GetLeftEncoderPinState(),
                       (unsigned int)SpeedPid_App_GetRightEncoderRawCounter(),
                       (unsigned int)SpeedPid_App_GetRightEncoderPinState());
}

static void Uart_App_SendBalanceDebug(void)
{
    Uart_App_SendCurveLine("balance_angle",
                           Balance_App_GetTargetCenti(),
                           Balance_App_GetAngleCenti());
    Uart_App_SendCurveLine("balance_rate",
                           0L,
                           Balance_App_GetRateCentiPerSecond());
    Uart_App_SendCurveLine("balance_output",
                           0L,
                           Balance_App_GetOutputCenti());
    Uart_App_SendCurveLine("balance_turn",
                           Balance_App_GetTurnTargetCenti(),
                           Balance_App_GetTurnOutputCenti());
    Uart_App_SendCurveLine("balance_turn_rate",
                           Balance_App_GetTurnTargetCenti(),
                           Balance_App_GetTurnRateCentiPerSecond());
    Uart_App_SendCurveLine("balance_heading",
                           0L,
                           Balance_App_GetHeadingErrorCenti());
    Uart_App_SendCurveLine("balance_speed",
                           Balance_App_GetMoveTargetCenti(),
                           Balance_App_GetSpeedFeedbackCenti());
    Uart_App_SendCurveLine("balance_integral",
                           0L,
                           Balance_App_GetSpeedIntegralCenti());
    Uart_App_SendCurveLine("balance_speed_out",
                           0L,
                           Balance_App_GetSpeedOutputCenti());
}

#if UART_BAUD_SCAN_MODE
static void Uart_App_SendBaudScanLine(void)
{
    Uart_Driver_Printf("BAUD_SCAN cfg=%lu\r\n",
                       (unsigned long)uart_baud_scan_table[uart_baud_scan_index]);
}

static void Uart_App_BaudScanTask(void)
{
    uint32_t now_ms = Scheduler_GetTickMs();
    uint32_t baud_count = sizeof(uart_baud_scan_table) / sizeof(uart_baud_scan_table[0]);

    if((uint32_t)(now_ms - uart_baud_scan_last_switch_ms) >= UART_BAUD_SCAN_HOLD_MS)
    {
        uart_baud_scan_last_switch_ms = now_ms;
        ++uart_baud_scan_index;
        if(uart_baud_scan_index >= baud_count)
        {
            uart_baud_scan_index = 0U;
        }

        Uart_Driver_SetBaudrate(uart_baud_scan_table[uart_baud_scan_index]);
        Uart_App_SendBaudScanLine();
        uart_baud_scan_last_send_ms = now_ms;
        return;
    }

    if((uint32_t)(now_ms - uart_baud_scan_last_send_ms) >= UART_BAUD_SCAN_SEND_MS)
    {
        uart_baud_scan_last_send_ms = now_ms;
        Uart_App_SendBaudScanLine();
    }
}
#endif

static void Uart_App_PushByte(uint8_t byte)
{
    uart_last_rx_ms = Scheduler_GetTickMs();

    if((byte == '\r') || (byte == '\n'))
    {
        if(uart_cmd_length > 0U)
        {
            uart_cmd_buffer[uart_cmd_length] = '\0';
            Uart_App_HandleCommand(uart_cmd_buffer);
            uart_cmd_length = 0U;
        }
        return;
    }

    if(uart_cmd_length < (UART_CMD_BUFFER_SIZE - 1U))
    {
        uart_cmd_buffer[uart_cmd_length] = (char)byte;
        ++uart_cmd_length;
    }
    else
    {
        uart_cmd_length = 0U;
        Balance_App_Stop();
        SpeedPid_App_Stop();
        Mg513_App_Stop();
        Uart_Driver_Printf("ERR LONG\r\n");
    }
}

void Uart_App_Init(void)
{
#if UART_BAUD_SCAN_MODE
    Uart_Driver_Init(uart_baud_scan_table[0]);
#else
    Uart_Driver_Init(UART_TEST_BAUDRATE);
#endif
    uart_cmd_length = 0U;
    uart_last_rx_ms = Scheduler_GetTickMs();
    uart_last_curve_ms = Scheduler_GetTickMs();
    uart_last_pid_fault = 0U;
    uart_open_loop_mode = 0U;
    uart_report_mode = UART_REPORT_SPEED;
    uart_open_loop_left = 0;
    uart_open_loop_right = 0;
#if UART_BAUD_SCAN_MODE
    uart_baud_scan_index = 0U;
    uart_baud_scan_last_switch_ms = Scheduler_GetTickMs();
    uart_baud_scan_last_send_ms = Scheduler_GetTickMs();
    Uart_App_SendBaudScanLine();
#else
    Uart_Driver_Printf("USART3 command test started\r\n");
    Uart_Driver_Printf("CMD: L n | R n | M l r | O l r | E | A | B/B?/BV/BF/BT/BR/BZ | P/PL/PR/PB | S\r\n");
    Uart_Driver_Printf("SystemClk:%lu\r\n", (unsigned long)SystemCoreClock);
    Uart_Driver_Printf("ChipID:%08lx\r\n", (unsigned long)DBGMCU_GetCHIPID());
#endif
}

void Uart_App_Task(void)
{
#if UART_BAUD_SCAN_MODE
    Uart_App_BaudScanTask();
#else
    uint8_t buffer[UART_RX_BUFFER_SIZE];
    size_t length;
    size_t index;

    length = Uart_Driver_Read(buffer, sizeof(buffer));
    if(length > 0U)
    {
        for(index = 0U; index < length; ++index)
        {
            Uart_App_PushByte(buffer[index]);
        }
    }

    if((uart_cmd_length > 0U) &&
       ((uint32_t)(Scheduler_GetTickMs() - uart_last_rx_ms) >= UART_CMD_IDLE_TIMEOUT_MS))
    {
        uart_cmd_buffer[uart_cmd_length] = '\0';
        Uart_App_HandleCommand(uart_cmd_buffer);
        uart_cmd_length = 0U;
    }

    if((uint32_t)(Scheduler_GetTickMs() - uart_last_curve_ms) >= UART_CURVE_PERIOD_MS)
    {
        uart_last_curve_ms = Scheduler_GetTickMs();
        if((SpeedPid_App_GetFault() != 0U) && (uart_last_pid_fault != SpeedPid_App_GetFault()))
        {
            uart_last_pid_fault = SpeedPid_App_GetFault();
            Uart_Driver_Printf("PID FAULT:NO_ENCODER_FEEDBACK\r\n");
        }
        if(uart_report_mode == UART_REPORT_ENCODER)
        {
            Uart_App_SendEncoderDebug();
        }
        else if(uart_report_mode == UART_REPORT_BALANCE)
        {
            Uart_App_SendBalanceDebug();
        }
        else if(uart_report_mode == UART_REPORT_SPEED)
        {
            Uart_App_SendSpeedCurve();
        }
    }
#endif
}


