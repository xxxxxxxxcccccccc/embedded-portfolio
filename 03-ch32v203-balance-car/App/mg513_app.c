#include "mg513_app.h"

#include "mg513_driver.h"

#define MG513_APP_TEST_SPEED_LIMIT 500

static int16_t mg513_left_target;
static int16_t mg513_right_target;
static int16_t mg513_left_feedback;
static int16_t mg513_right_feedback;

static int16_t Mg513_App_LimitSpeed(int16_t speed)
{
    if(speed > MG513_APP_TEST_SPEED_LIMIT)
    {
        return MG513_APP_TEST_SPEED_LIMIT;
    }

    if(speed < -MG513_APP_TEST_SPEED_LIMIT)
    {
        return -MG513_APP_TEST_SPEED_LIMIT;
    }

    return speed;
}

void Mg513_App_Init(void)
{
    Mg513_Driver_Init();
    Mg513_App_Stop();
}

void Mg513_App_Task(void)
{
}

void Mg513_App_SetTestSpeed(int16_t left_speed, int16_t right_speed)
{
    mg513_left_target = Mg513_App_LimitSpeed(left_speed);
    mg513_right_target = Mg513_App_LimitSpeed(right_speed);

    mg513_left_feedback = mg513_left_target;
    mg513_right_feedback = mg513_right_target;

    Mg513_Driver_SetBothSpeed(mg513_left_target, mg513_right_target);
}

void Mg513_App_Stop(void)
{
    Mg513_App_SetTestSpeed(0, 0);
}

int16_t Mg513_App_GetLeftTarget(void)
{
    return mg513_left_target;
}

int16_t Mg513_App_GetRightTarget(void)
{
    return mg513_right_target;
}

int16_t Mg513_App_GetLeftFeedback(void)
{
    return mg513_left_feedback;
}

int16_t Mg513_App_GetRightFeedback(void)
{
    return mg513_right_feedback;
}
