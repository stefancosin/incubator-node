#ifndef INCUBATOR_CONFIG_H
#define INCUBATOR_CONFIG_H

#include "driver/gpio.h"
#include "driver/i2c.h"

#define DHT11_GPIO                 GPIO_NUM_4

#define LCD_I2C_PORT               I2C_NUM_0
#define LCD_I2C_ADDR               0x27
#define LCD_I2C_SDA_GPIO           GPIO_NUM_21
#define LCD_I2C_SCL_GPIO           GPIO_NUM_22
#define LCD_BOOT_SCREEN_MS         5000
#define LCD_RELAY_SETTLE_MS        100

#define HEATER_RELAY_GPIO          GPIO_NUM_19
#define COOLER_GPIO                GPIO_NUM_23
#define ALARM_GPIO                 GPIO_NUM_18

#define STEPPER_IN1_GPIO           GPIO_NUM_25
#define STEPPER_IN2_GPIO           GPIO_NUM_26
#define STEPPER_IN3_GPIO           GPIO_NUM_27
#define STEPPER_IN4_GPIO           GPIO_NUM_14

#define STEPPER_STEPS_180_DEG      2048

#define STEPPER_STEP_DELAY_MS      2

#define TEMP_LOW_C                 37.0f
#define TEMP_HIGH_C                38.0f

#define TEMP_THRESHOLD_MIN_C       0.0f
#define TEMP_THRESHOLD_MAX_C       50.0f

#define SENSOR_READ_INTERVAL_MS    2000

#define EGG_TURN_INTERVAL_MS       (60UL * 60UL * 1000UL)

#define SENSOR_FAULT_THRESHOLD     3

#define BROKER_UNREACHABLE_MS      60000

#define CONTROL_QUEUE_LENGTH       10
#define MOTOR_QUEUE_LENGTH         5

#define QUEUE_SEND_TIMEOUT_MS      100

#define TASK_PRIORITY              5
#define SENSOR_TASK_STACK_BYTES    4096
#define MOTOR_TASK_STACK_BYTES     4096
#define CONTROL_TASK_STACK_BYTES   4096

#define SENSOR_TASK_CORE           1

#define MQTT_TOPIC_ROOT                    "incubator"
#define MQTT_SEGMENT_SENSORS               "sensors"
#define MQTT_SEGMENT_PERIPHERALS           "peripherals"
#define MQTT_SEGMENT_SET                   "set"
#define MQTT_SEGMENT_STATE                 "state"

#define MQTT_TOPIC_SENSOR_PREFIX           MQTT_TOPIC_ROOT "/" MQTT_SEGMENT_SENSORS "/"
#define MQTT_TOPIC_PERIPHERAL_PREFIX       MQTT_TOPIC_ROOT "/" MQTT_SEGMENT_PERIPHERALS "/"
#define MQTT_TOPIC_PERIPHERAL_SET_SUFFIX   "/" MQTT_SEGMENT_SET
#define MQTT_TOPIC_PERIPHERAL_STATE_SUFFIX "/" MQTT_SEGMENT_STATE
#define MQTT_TOPIC_PERIPHERAL_SET_FILTER   MQTT_TOPIC_PERIPHERAL_PREFIX "+" MQTT_TOPIC_PERIPHERAL_SET_SUFFIX
#define MQTT_TOPIC_NO_SUFFIX               ""

#define MQTT_PAYLOAD_ON            "on"
#define MQTT_PAYLOAD_OFF           "off"
#define MQTT_PAYLOAD_AUTO          "auto"
#define MQTT_PAYLOAD_MANUAL        "manual"

#define PERIPHERAL_NAME_HEATER     "heater"
#define PERIPHERAL_NAME_COOLER     "cooler"
#define PERIPHERAL_NAME_ALARM      "alarm"
#define PERIPHERAL_NAME_MOTOR      "motor"
#define PERIPHERAL_NAME_MODE       "mode"
#define PERIPHERAL_NAME_TEMP_LOW   "temp_low"
#define PERIPHERAL_NAME_TEMP_HIGH  "temp_high"

#define SENSOR_NAME_TEMPERATURE    "temperature"
#define SENSOR_NAME_HUMIDITY       "humidity"

#endif /* INCUBATOR_CONFIG_H */
