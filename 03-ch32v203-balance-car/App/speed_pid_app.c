#include "speed_pid_app.h"

#include "encoder_driver.h"
#include "mg513_driver.h"

#define SPEED_PID_TARGET_LIMIT 300.0f
#define SPEED_PID_FILTER_ALPHA_LEFT 0.15f
#define SPEED_PID_FILTER_ALPHA_RIGHT 0.15f

#define SPEED_PID_LEFT_FEEDBACK_SIGN 1.0f
#define SPEED_PID_RIGHT_FEEDBACK_SIGN 1.0f

#define SPEED_PID_OUTPUT_LIMIT 1000.0f
#define SPEED_PID_NO_FEEDBACK_LIMIT_TICKS 50U
#define SPEED_PID_NO_FEEDBACK_OUTPUT_THRESHOLD 80.0f
#define SPEED_PID_NO_FEEDBACK_SPEED_THRESHOLD 1.0f

#define SPEED_PID_FAULT_NONE 0U
#define SPEED_PID_FAULT_NO_ENCODER_FEEDBACK 1U

typedef struct
{
    float kp;
    float ki;
    float kd;
    float out_min;
    float out_max;
} SpeedPid_Params_t;

typedef struct
{
    float target;
    float output;
    float error_last;
    float error_prev;
} SpeedPid_Controller_t;

static SpeedPid_Params_t speed_pid_left_params =
{
    0.60f,
    0.068f,
    4.665f,
    -999.0f,
    999.0f,
};

static SpeedPid_Params_t speed_pid_right_params =
{
    1.5f,
    0.055f,
    6.5f,
    -999.0f,
    999.0f,
};

static SpeedPid_Controller_t speed_pid_left;
static SpeedPid_Controller_t speed_pid_right;
static float speed_pid_left_feedback;
static float speed_pid_right_feedback;
static uint8_t speed_pid_running;
static uint8_t speed_pid_fault;
static uint16_t speed_pid_no_feedback_ticks;
static int16_t speed_pid_left_encoder_delta;
static int16_t speed_pid_right_encoder_delta;
static int32_t speed_pid_left_encoder_total;
static int32_t speed_pid_right_encoder_total;
static uint8_t speed_pid_encoder_direct_debug;

static float SpeedPid_App_AbsFloat(float value)
{
    if(value < 0.0f)
    {
        return -value;
    }

    return value;
}

static float SpeedPid_App_ConstrainFloat(float value, float min_value, float max_value)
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

static int16_t SpeedPid_App_ConstrainOutputToMotor(float value)
{
    value = SpeedPid_App_ConstrainFloat(value,
                                        -SPEED_PID_OUTPUT_LIMIT,
                                        SPEED_PID_OUTPUT_LIMIT);

    if(value >= 0.0f)
    {
        return (int16_t)(value + 0.5f);
    }

    return (int16_t)(value - 0.5f);
}

static int32_t SpeedPid_App_FloatToCenti(float value)
{
    if(value >= 0.0f)
    {
        return (int32_t)(value * 100.0f + 0.5f);
    }

    return (int32_t)(value * 100.0f - 0.5f);
}

static int32_t SpeedPid_App_FloatToMilli(float value)
{
    if(value >= 0.0f)
    {
        return (int32_t)(value * 1000.0f + 0.5f);
    }

    return (int32_t)(value * 1000.0f - 0.5f);
}

static void SpeedPid_App_ResetController(SpeedPid_Controller_t *pid)
{
    pid->output = 0.0f;
    pid->error_last = 0.0f;
    pid->error_prev = 0.0f;
}

static float SpeedPid_App_CalcIncremental(SpeedPid_Controller_t *pid,
                                          const SpeedPid_Params_t *params,
                                          float feedback)
{
    float error = pid->target - feedback;
    float delta_output = params->kp * (error - pid->error_last) +
                         params->ki * error +
                         params->kd * (error - 2.0f * pid->error_last + pid->error_prev);

    pid->output += delta_output;
    pid->output = SpeedPid_App_ConstrainFloat(pid->output, params->out_min, params->out_max);

    pid->error_prev = pid->error_last;
    pid->error_last = error;

    return pid->output;
}

static float SpeedPid_App_LimitTarget(int16_t target)
{
    return SpeedPid_App_ConstrainFloat((float)target,
                                       -SPEED_PID_TARGET_LIMIT,
                                       SPEED_PID_TARGET_LIMIT);
}

void SpeedPid_App_Init(void)
{
    Encoder_Driver_Init();

    speed_pid_left.target = 0.0f;
    speed_pid_right.target = 0.0f;
    speed_pid_left_feedback = 0.0f;
    speed_pid_right_feedback = 0.0f;
    speed_pid_running = 0U;
    speed_pid_fault = SPEED_PID_FAULT_NONE;
    speed_pid_no_feedback_ticks = 0U;
    speed_pid_left_encoder_delta = 0;
    speed_pid_right_encoder_delta = 0;
    speed_pid_left_encoder_total = 0;
    speed_pid_right_encoder_total = 0;
    speed_pid_encoder_direct_debug = 0U;

    SpeedPid_App_ResetController(&speed_pid_left);
    SpeedPid_App_ResetController(&speed_pid_right);
}

void SpeedPid_App_Task(void)
{
    float left_raw;
    float right_raw;
    float left_output;
    float right_output;

    if(speed_pid_encoder_direct_debug != 0U)
    {
        return;
    }

    speed_pid_left_encoder_delta = Encoder_Driver_ReadLeftDelta();
    speed_pid_right_encoder_delta = Encoder_Driver_ReadRightDelta();
    speed_pid_left_encoder_total += speed_pid_left_encoder_delta;
    speed_pid_right_encoder_total += speed_pid_right_encoder_delta;

    left_raw = SPEED_PID_LEFT_FEEDBACK_SIGN * (float)speed_pid_left_encoder_delta;
    right_raw = SPEED_PID_RIGHT_FEEDBACK_SIGN * (float)speed_pid_right_encoder_delta;

    speed_pid_left_feedback = SPEED_PID_FILTER_ALPHA_LEFT * left_raw +
                              (1.0f - SPEED_PID_FILTER_ALPHA_LEFT) * speed_pid_left_feedback;
    speed_pid_right_feedback = SPEED_PID_FILTER_ALPHA_RIGHT * right_raw +
                               (1.0f - SPEED_PID_FILTER_ALPHA_RIGHT) * speed_pid_right_feedback;

    if(speed_pid_running == 0U)
    {
        return;
    }

    left_output = SpeedPid_App_CalcIncremental(&speed_pid_left,
                                               &speed_pid_left_params,
                                               speed_pid_left_feedback);
    right_output = SpeedPid_App_CalcIncremental(&speed_pid_right,
                                                &speed_pid_right_params,
                                                speed_pid_right_feedback);

    if(((SpeedPid_App_AbsFloat(speed_pid_left.target) > 0.5f) ||
        (SpeedPid_App_AbsFloat(speed_pid_right.target) > 0.5f)) &&
       (SpeedPid_App_AbsFloat(speed_pid_left_feedback) < SPEED_PID_NO_FEEDBACK_SPEED_THRESHOLD) &&
       (SpeedPid_App_AbsFloat(speed_pid_right_feedback) < SPEED_PID_NO_FEEDBACK_SPEED_THRESHOLD) &&
       ((SpeedPid_App_AbsFloat(left_output) > SPEED_PID_NO_FEEDBACK_OUTPUT_THRESHOLD) ||
        (SpeedPid_App_AbsFloat(right_output) > SPEED_PID_NO_FEEDBACK_OUTPUT_THRESHOLD)))
    {
        ++speed_pid_no_feedback_ticks;
        if(speed_pid_no_feedback_ticks >= SPEED_PID_NO_FEEDBACK_LIMIT_TICKS)
        {
            speed_pid_fault = SPEED_PID_FAULT_NO_ENCODER_FEEDBACK;
            speed_pid_running = 0U;
            SpeedPid_App_ResetController(&speed_pid_left);
            SpeedPid_App_ResetController(&speed_pid_right);
            Mg513_Driver_SetBothSpeed(0, 0);
            return;
        }
    }
    else
    {
        speed_pid_no_feedback_ticks = 0U;
    }

    Mg513_Driver_SetBothSpeed(SpeedPid_App_ConstrainOutputToMotor(left_output),
                              SpeedPid_App_ConstrainOutputToMotor(right_output));
}

void SpeedPid_App_SetTarget(int16_t left_target, int16_t right_target)
{
    speed_pid_left.target = SpeedPid_App_LimitTarget(left_target);
    speed_pid_right.target = SpeedPid_App_LimitTarget(right_target);
    speed_pid_running = 1U;
    speed_pid_fault = SPEED_PID_FAULT_NONE;
    speed_pid_no_feedback_ticks = 0U;
    speed_pid_encoder_direct_debug = 0U;
}

void SpeedPid_App_Stop(void)
{
    speed_pid_running = 0U;
    speed_pid_left.target = 0.0f;
    speed_pid_right.target = 0.0f;
    speed_pid_fault = SPEED_PID_FAULT_NONE;
    speed_pid_no_feedback_ticks = 0U;
    speed_pid_encoder_direct_debug = 0U;
    SpeedPid_App_ResetController(&speed_pid_left);
    SpeedPid_App_ResetController(&speed_pid_right);
    Mg513_Driver_SetBothSpeed(0, 0);
}

uint8_t SpeedPid_App_GetFault(void)
{
    return speed_pid_fault;
}

void SpeedPid_App_SetEncoderDirectDebug(uint8_t enable)
{
    speed_pid_encoder_direct_debug = enable;
    if(enable != 0U)
    {
        speed_pid_running = 0U;
        Encoder_Driver_ResetCounters();
    }
}

void SpeedPid_App_ResetEncoderDebugCounter(void)
{
    speed_pid_left_encoder_delta = 0;
    speed_pid_right_encoder_delta = 0;
    speed_pid_left_encoder_total = 0;
    speed_pid_right_encoder_total = 0;
    Encoder_Driver_ResetCounters();
}

void SpeedPid_App_SetLeftParams(float kp, float ki, float kd)
{
    speed_pid_left_params.kp = kp;
    speed_pid_left_params.ki = ki;
    speed_pid_left_params.kd = kd;
    SpeedPid_App_ResetController(&speed_pid_left);
}

void SpeedPid_App_SetRightParams(float kp, float ki, float kd)
{
    speed_pid_right_params.kp = kp;
    speed_pid_right_params.ki = ki;
    speed_pid_right_params.kd = kd;
    SpeedPid_App_ResetController(&speed_pid_right);
}

int32_t SpeedPid_App_GetLeftTargetCenti(void)
{
    return SpeedPid_App_FloatToCenti(speed_pid_left.target);
}

int32_t SpeedPid_App_GetRightTargetCenti(void)
{
    return SpeedPid_App_FloatToCenti(speed_pid_right.target);
}

int32_t SpeedPid_App_GetLeftFeedbackCenti(void)
{
    return SpeedPid_App_FloatToCenti(speed_pid_left_feedback);
}

int32_t SpeedPid_App_GetRightFeedbackCenti(void)
{
    return SpeedPid_App_FloatToCenti(speed_pid_right_feedback);
}

int32_t SpeedPid_App_GetLeftOutputCenti(void)
{
    return SpeedPid_App_FloatToCenti(speed_pid_left.output);
}

int32_t SpeedPid_App_GetRightOutputCenti(void)
{
    return SpeedPid_App_FloatToCenti(speed_pid_right.output);
}

int16_t SpeedPid_App_GetLeftEncoderDelta(void)
{
    return speed_pid_left_encoder_delta;
}

int16_t SpeedPid_App_GetRightEncoderDelta(void)
{
    return speed_pid_right_encoder_delta;
}

int32_t SpeedPid_App_GetLeftEncoderTotal(void)
{
    return speed_pid_left_encoder_total;
}

int32_t SpeedPid_App_GetRightEncoderTotal(void)
{
    return speed_pid_right_encoder_total;
}

uint16_t SpeedPid_App_GetLeftEncoderRawCounter(void)
{
    return Encoder_Driver_GetLeftRawCounter();
}

uint16_t SpeedPid_App_GetRightEncoderRawCounter(void)
{
    return Encoder_Driver_GetRightRawCounter();
}

uint8_t SpeedPid_App_GetLeftEncoderPinState(void)
{
    return Encoder_Driver_GetLeftPinState();
}

uint8_t SpeedPid_App_GetRightEncoderPinState(void)
{
    return Encoder_Driver_GetRightPinState();
}

int32_t SpeedPid_App_GetLeftKpMilli(void)
{
    return SpeedPid_App_FloatToMilli(speed_pid_left_params.kp);
}

int32_t SpeedPid_App_GetLeftKiMilli(void)
{
    return SpeedPid_App_FloatToMilli(speed_pid_left_params.ki);
}

int32_t SpeedPid_App_GetLeftKdMilli(void)
{
    return SpeedPid_App_FloatToMilli(speed_pid_left_params.kd);
}

int32_t SpeedPid_App_GetRightKpMilli(void)
{
    return SpeedPid_App_FloatToMilli(speed_pid_right_params.kp);
}

int32_t SpeedPid_App_GetRightKiMilli(void)
{
    return SpeedPid_App_FloatToMilli(speed_pid_right_params.ki);
}

int32_t SpeedPid_App_GetRightKdMilli(void)
{
    return SpeedPid_App_FloatToMilli(speed_pid_right_params.kd);
}
