#include <unity.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "SensorProtocol.h"

static void test_layout(void) {
    static_assert(sizeof(sensor_frame_t)==56,"LoRa protocol size changed");
    static_assert(offsetof(sensor_frame_t,magic)==0,"magic offset");
    static_assert(offsetof(sensor_frame_t,unixTime)==8,"time offset");
    static_assert(offsetof(sensor_frame_t,statusBits)==43,"status offset");
    static_assert(offsetof(sensor_frame_t,crc)==54,"CRC must be last");
}
static void test_crc(void) {
    const uint8_t check[]={'1','2','3','4','5','6','7','8','9'};
    TEST_ASSERT_EQUAL_HEX16(0x29B1,sensor_crc16(check,sizeof(check)));
    sensor_frame_t frame={}; frame.magic=SENSOR_FRAME_MAGIC; frame.version=1;
    frame.crc=sensor_crc16((uint8_t*)&frame,sizeof(frame)-2);
    TEST_ASSERT_NOT_EQUAL(0,frame.crc); uint16_t old=frame.crc; frame.pm25=1;
    TEST_ASSERT_NOT_EQUAL(old,sensor_crc16((uint8_t*)&frame,sizeof(frame)-2));
}
static void test_scaling(void) {
    TEST_ASSERT_EQUAL_INT16(2534,sensor_scaled(25.34f,100));
    TEST_ASSERT_EQUAL_INT16(-525,sensor_scaled(-5.25f,100));
    TEST_ASSERT_EQUAL_INT16(-1,sensor_scaled(NAN,100));
    TEST_ASSERT_EQUAL_INT16(INT16_MAX,sensor_scaled(99999.0f,100));
}
static void test_status_bits(void) {
    uint16_t s=sensor_status_pack(2,1,3,5,4,0x0B);
    TEST_ASSERT_EQUAL(2,s&3); TEST_ASSERT_EQUAL(1,(s>>2)&3); TEST_ASSERT_EQUAL(3,(s>>4)&3);
    TEST_ASSERT_EQUAL(5,(s>>6)&7); TEST_ASSERT_EQUAL(4,(s>>9)&7); TEST_ASSERT_EQUAL(0x0B,(s>>12)&15);
}
void setUp(void) {} void tearDown(void) {}
int main(void) {
    UNITY_BEGIN(); RUN_TEST(test_layout); RUN_TEST(test_crc); RUN_TEST(test_scaling);
    RUN_TEST(test_status_bits); return UNITY_END();
}
