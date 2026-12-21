#include "balance_app.h"

#include "mg513_app.h"
#include "mpu6050_app.h"
#include "speed_pid_app.h"

#define BALANCE_DEFAULT_ZERO_Y_CENTI (-415L)
#define BALANCE_DEFAULT_KP (-69.0f)
#define BALANCE_DEFAULT_KD (-0.6f)
#define BALANCE_DEFAULT_SPEED_KP 16.0f
#define BALANCE_DEFAULT_SPEED_KI 0.005f
#define BALANCE_OUTPUT_LIMIT 500.0f
#define BALANCE_FALL_LIMIT_CENTI 6000L
#define BALANCE_TARGET_OFFSET_LIMIT 10.0f
#define BALANCE_SPEED_FILTER_ALPHA 0.30f
#define BALANCE_SPEED_INTEGRAL_LIMIT 20000.0f
#define BALANCE_KP_MIN_ABS 0.001f
#define BALANCE_TURN_OUTPUT_LIMIT 150
#define BALANCE_TURN_RATE_LIMIT 150.0f
#define BALANCE_DEFAULT_TURN_KP 1.0f
#define BALANCE_HEADING_KP 4.0f
#define BALANCE_MOVE_TARGET_LIMIT 10.0f

static float balance_kp;
static float balance_kd;
static float balance_speed_kp;
static float balance_speed_ki;
static float balance_move_target;
static float balance_turn_target_rate;
static float balance_turn_kp;
static uint8_t balance_heading_hold_enabled;
static int16_t balance_turn_output;
static uint8_t balance_running;
static int32_t balance_zero_centi;
static int32_t balance_target_centi;
static int32_t balance_angle_centi;
static int32_t balance_error_centi;
static int32_t balance_rate_centi_per_second;
static int32_t balance_speed_feedback_centi;
static int32_t balance_move_target_centi;
static int32_t balance_speed_integral_centi;
static int32_t balance_speed_output_centi;
static int32_t balance_output_centi;
static int32_t balance_turn_target_centi;
static int32_t balance_heading_target_centi;
static int32_t balance_heading_error_centi;
static int32_t balance_turn_rate_centi_per_second;
static int32_t balance_turn_output_centi;
static float balance_speed_filtered;
static float balance_speed_integral;

static float Balance_App_ConstrainFloat(float value, float min_value, float max_value)
{
    if(value > max_value)
    {
        return max_value;
    }

    if(value < min_value)
    {
        return min_value;
    }

    return value;
}

static int16_t Balance_App_FloatToMotor(float value)
{
    value = Balance_App_ConstrainFloat(value,
                                       -BALANCE_OUTPUT_LIMIT,
                                       BALANCE_OUTPUT_LIMIT);

    if(value >= 0.0f)
    {
        return (int16_t)(value + 0.5f);
    }

    return (int16_t)(value - 0.5f);
}

static int32_t Balance_App_FloatToCenti(float value)
{
    if(value >= 0.0f)
    {
        return (int32_t)(value * 100.0f + 0.5f);
    }

    return (int32_t)(value * 100.0f - 0.5f);
}

static int32_t Balance_App_FloatToMilli(float value)
{
    if(value >= 0.0f)
    {
        return (int32_t)(value * 1000.0f + 0.5f);
    }

    return (int32_t)(value * 1000.0f - 0.5f);
}

static int32_t Balance_App_AbsInt32(int32_t value)
{
    if(value < 0)
    {
        return -value;
    }

    return value;
}

static int16_t Balance_App_ConstrainInt16(int16_t value, int16_t min_value, int16_t max_value)
{
    if(value > max_value)
    {
        return max_value;
    }

    if(value < min_value)
    {
        return min_value;
    }

    return value;
}

void Balance_App_Init(void)
{
    balance_kp = BALANCE_DEFAULT_KP;
    balance_kd = BALANCE_DEFAULT_KD;
    balance_speed_kp = BALANCE_DEFAULT_SPEED_KP;
    balance_speed_ki = BALANCE_DEFAULT_SPEED_KI;
    balance_move_target = 0.0f;
    balance_turn_target_rate = 0.0f;
    balance_turn_kp = BALANCE_DEFAULT_TURN_KP;
    balance_heading_hold_enabled = 0U;
    balance_turn_output = 0;
    balance_running = 0U;
    balance_zero_centi = BALANCE_DEFAULT_ZERO_Y_CENTI;
    balance_target_centi = BALANCE_DEFAULT_ZERO_Y_CENTI;
    balance_angle_centi = 0L;
    balance_error_centi = 0L;
    balance_rate_centi_per_second = 0L;
    balance_speed_feedback_centi = 0L;
    balance_move_target_centi = 0L;
    balance_speed_integral_centi = 0L;
    balance_speed_output_centi = 0L;
    balance_output_centi = 0L;
    balance_turn_target_centi = 0L;
    balance_heading_target_centi = 0L;
    balance_heading_error_centi = 0L;
    balance_turn_rate_centi_per_second = 0L;
    balance_turn_output_centi = 0L;
    balance_speed_filtered = 0.0f;
    balance_speed_integral = 0.0f;
}

void Balance_App_Task(void)
{
    float output;
    float speed_raw;
    float speed_error;
    float velocity_output;
    float speed_angle_offset;
    float target_angle;
    float turn_error;
    float turn_rate_target;
    float turn_output;
    int16_t motor_output;
    int16_t left_motor_output;
    int16_t right_motor_output;

    if(balance_running == 0U)
    {
        return;
    }

    if(Mpu6050_App_IsReady() == 0U)
    {
        Balance_App_Stop();
        return;
    }

    balance_angle_centi = Mpu6050_App_GetYAngleCenti();
    balance_rate_centi_per_second = Mpu6050_App_GetYGyroCentiPerSecond();
    balance_turn_rate_centi_per_second = Mpu6050_App_GetZGyroCentiPerSecond();

    if(Balance_App_AbsInt32(balance_angle_centi - balance_zero_centi) > BALANCE_FALL_LIMIT_CENTI)
    {
        Balance_App_Stop();
        return;
    }

    speed_raw = ((float)SpeedPid_App_GetLeftEncoderDelta() +
                 (float)SpeedPid_App_GetRightEncoderDelta()) * 0.5f;
    speed_error = speed_raw - balance_move_target;
    balance_speed_filtered = BALANCE_SPEED_FILTER_ALPHA * speed_error +
                             (1.0f - BALANCE_SPEED_FILTER_ALPHA) * balance_speed_filtered;
    balance_speed_integral += balance_speed_filtered;
    balance_speed_integral = Balance_App_ConstrainFloat(balance_speed_integral,
                                                        -BALANCE_SPEED_INTEGRAL_LIMIT,
                                                        BALANCE_SPEED_INTEGRAL_LIMIT);

    velocity_output = balance_speed_kp * balance_speed_filtered +
                      balance_speed_ki * balance_speed_integral;
    if((balance_kp > BALANCE_KP_MIN_ABS) || (balance_kp < -BALANCE_KP_MIN_ABS))
    {
        speed_angle_offset = -velocity_output / balance_kp;
    }
    else
    {
        speed_angle_offset = 0.0f;
    }

    speed_angle_offset = Balance_App_ConstrainFloat(speed_angle_offset,
                                                    -BALANCE_TARGET_OFFSET_LIMIT,
                                                    BALANCE_TARGET_OFFSET_LIMIT);
    target_angle = ((float)balance_zero_centi / 100.0f) +
                   speed_angle_offset;
    balance_target_centi = Balance_App_FloatToCenti(target_angle);
    balance_error_centi = balance_angle_centi - balance_target_centi;

    balance_speed_feedback_centi = Balance_App_FloatToCenti(balance_speed_filtered);
    balance_move_target_centi = Balance_App_FloatToCenti(balance_move_target);
    balance_speed_integral_centi = Balance_App_FloatToCenti(balance_speed_integral);
    balance_speed_output_centi = Balance_App_FloatToCenti(speed_angle_offset);

    output = balance_kp * ((float)balance_error_centi / 100.0f) +
             balance_kd * ((float)balance_rate_centi_per_second / 100.0f);
    motor_output = Balance_App_FloatToMotor(output);
    balance_output_centi = Balance_App_FloatToCenti((float)motor_output);

    turn_rate_target = balance_turn_target_rate;
    if((balance_heading_hold_enabled != 0U) &&
       (balance_turn_target_rate > -0.001f) &&
       (balance_turn_target_rate < 0.001f))
    {
        balance_heading_error_centi = balance_heading_target_centi -
                                      Mpu6050_App_GetZAngleCenti();
        turn_rate_target += BALANCE_HEADING_KP *
                            ((float)balance_heading_error_centi / 100.0f);
        turn_rate_target = Balance_App_ConstrainFloat(turn_rate_target,
                                                       -BALANCE_TURN_RATE_LIMIT,
                                                       BALANCE_TURN_RATE_LIMIT);
    }
    else
    {
        balance_heading_error_centi = 0L;
    }

    turn_error = turn_rate_target -
                 ((float)balance_turn_rate_centi_per_second / 100.0f);
    turn_output = balance_turn_kp * turn_error;
    balance_turn_output = Balance_App_ConstrainInt16(Balance_App_FloatToMotor(turn_output),
                                                     -BALANCE_TURN_OUTPUT_LIMIT,
                                                     BALANCE_TURN_OUTPUT_LIMIT);
    balance_turn_output_centi = (int32_t)balance_turn_output * 100L;

    left_motor_output = Balance_App_FloatToMotor((float)motor_output - (float)balance_turn_output);
    right_motor_output = Balance_App_FloatToMotor((float)motor_output + (float)balance_turn_output);
    Mg513_App_SetTestSpeed(left_motor_output, right_motor_output);
}

void Balance_App_Start(float kp, float kd)
{
    balance_kp = kp;
    balance_kd = kd;
    balance_angle_centi = Mpu6050_App_GetYAngleCenti();
    balance_target_centi = balance_zero_centi;
    balance_error_centi = balance_angle_centi - balance_target_centi;
    balance_rate_centi_per_second = 0L;
    balance_speed_feedback_centi = 0L;
    balance_move_target = 0.0f;
    balance_move_target_centi = 0L;
    balance_speed_integral_centi = 0L;
    balance_speed_output_centi = 0L;
    balance_output_centi = 0L;
    balance_turn_target_rate = 0.0f;
    balance_heading_hold_enabled = 0U;
    balance_heading_target_centi = 0L;
    balance_heading_error_centi = 0L;
    balance_turn_target_centi = 0L;
    balance_turn_rate_centi_per_second = 0L;
    balance_turn_output = 0;
    balance_turn_output_centi = 0L;
    balance_speed_filtered = 0.0f;
    balance_speed_integral = 0.0f;
    Balance_App_ResetPosition();
    balance_running = 1U;
}

void Balance_App_StartCurrent(void)
{
    Balance_App_Start(balance_kp, balance_kd);
}

void Balance_App_Stop(void)
{
    balance_running = 0U;
    balance_target_centi = balance_zero_centi;
    balance_error_centi = balance_angle_centi - balance_target_centi;
    balance_rate_centi_per_second = 0L;
    balance_speed_feedback_centi = 0L;
    balance_move_target = 0.0f;
    balance_move_target_centi = 0L;
    balance_speed_integral_centi = 0L;
    balance_speed_output_centi = 0L;
    balance_output_centi = 0L;
    balance_turn_target_rate = 0.0f;
    balance_heading_hold_enabled = 0U;
    balance_heading_target_centi = 0L;
    balance_heading_error_centi = 0L;
    balance_turn_target_centi = 0L;
    balance_turn_rate_centi_per_second = 0L;
    balance_turn_output = 0;
    balance_turn_output_centi = 0L;
    balance_speed_filtered = 0.0f;
    balance_speed_integral = 0.0f;
    Mg513_App_Stop();
}

void Balance_App_SetSpeedLoop(float speed_kp, float speed_ki)
{
    balance_speed_kp = speed_kp;
    balance_speed_ki = speed_ki;
}

void Balance_App_SetTurn(int16_t turn_output)
{
    balance_turn_target_rate = Balance_App_ConstrainFloat((float)turn_output,
                                                          -BALANCE_TURN_RATE_LIMIT,
                                                          BALANCE_TURN_RATE_LIMIT);
    balance_turn_target_centi = Balance_App_FloatToCenti(balance_turn_target_rate);
    if((balance_turn_target_rate > -0.001f) && (balance_turn_target_rate < 0.001f) &&
       ((balance_move_target > 0.001f) || (balance_move_target < -0.001f)))
    {
        balance_heading_target_centi = Mpu6050_App_GetZAngleCenti();
        balance_heading_error_centi = 0L;
        balance_heading_hold_enabled = 1U;
    }
    else if((balance_turn_target_rate > 0.001f) || (balance_turn_target_rate < -0.001f))
    {
        balance_heading_hold_enabled = 0U;
        balance_heading_error_centi = 0L;
    }
}

void Balance_App_SetTurnKp(float turn_kp)
{
    balance_turn_kp = turn_kp;
}

void Balance_App_SetMoveTarget(float move_target)
{
    balance_move_target = Balance_App_ConstrainFloat(move_target,
                                                     -BALANCE_MOVE_TARGET_LIMIT,
                                                     BALANCE_MOVE_TARGET_LIMIT);
    balance_move_target_centi = Balance_App_FloatToCenti(balance_move_target);
    if((balance_move_target > 0.001f) || (balance_move_target < -0.001f))
    {
        if((balance_turn_target_rate > -0.001f) && (balance_turn_target_rate < 0.001f))
        {
            balance_heading_target_centi = Mpu6050_App_GetZAngleCenti();
            balance_heading_error_centi = 0L;
            balance_heading_hold_enabled = 1U;
        }
    }
    else
    {
        balance_heading_hold_enabled = 0U;
        balance_heading_error_centi = 0L;
    }
    Balance_App_ResetPosition();
}

void Balance_App_ResetPosition(void)
{
    balance_speed_filtered = 0.0f;
    balance_speed_integral = 0.0f;
    balance_speed_feedback_centi = 0L;
    balance_speed_integral_centi = 0L;
    balance_speed_output_centi = 0L;
}

void Balance_App_SetZeroCenti(int32_t zero_centi)
{
    balance_zero_centi = zero_centi;
    balance_target_centi = balance_zero_centi;
    balance_error_centi = balance_angle_centi - balance_target_centi;
}

uint8_t Balance_App_IsRunning(void)
{
    return balance_running;
}

int32_t Balance_App_GetAngleCenti(void)
{
    return balance_angle_centi;
}

int32_t Balance_App_GetErrorCenti(void)
{
    return balance_error_centi;
}

int32_t Balance_App_GetZeroCenti(void)
{
    return balance_zero_centi;
}

int32_t Balance_App_GetTargetCenti(void)
{
    return balance_target_centi;
}

int32_t Balance_App_GetRateCentiPerSecond(void)
{
    return balance_rate_centi_per_second;
}

int32_t Balance_App_GetOutputCenti(void)
{
    return balance_output_centi;
}

int32_t Balance_App_GetTurnOutputCenti(void)
{
    return balance_turn_output_centi;
}

int32_t Balance_App_GetTurnTargetCenti(void)
{
    return balance_turn_target_centi;
}

int32_t Balance_App_GetTurnRateCentiPerSecond(void)
{
    return balance_turn_rate_centi_per_second;
}

int32_t Balance_App_GetHeadingErrorCenti(void)
{
    return balance_heading_error_centi;
}

int32_t Balance_App_GetTurnKpMilli(void)
{
    return Balance_App_FloatToMilli(balance_turn_kp);
}

int32_t Balance_App_GetSpeedFeedbackCenti(void)
{
    return balance_speed_feedback_centi;
}

int32_t Balance_App_GetMoveTargetCenti(void)
{
    return balance_move_target_centi;
}

int32_t Balance_App_GetSpeedIntegralCenti(void)
{
    return balance_speed_integral_centi;
}

int32_t Balance_App_GetSpeedOutputCenti(void)
{
    return balance_speed_output_centi;
}

int32_t Balance_App_GetKpMilli(void)
{
    return Balance_App_FloatToMilli(balance_kp);
}

int32_t Balance_App_GetKdMilli(void)
{
    return Balance_App_FloatToMilli(balance_kd);
}

int32_t Balance_App_GetSpeedKpMilli(void)
{
    return Balance_App_FloatToMilli(balance_speed_kp);
}

int32_t Balance_App_GetSpeedKiMilli(void)
{
    return Balance_App_FloatToMilli(balance_speed_ki);
}



