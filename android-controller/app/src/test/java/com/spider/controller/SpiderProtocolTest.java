package com.spider.controller;

import org.junit.Test;
import static org.junit.Assert.assertEquals;

public class SpiderProtocolTest {
    @Test
    public void formatServoCommand_formatsThreeDigitsAndClampsBounds() {
        assertEquals("s000", SpiderTcpClient.formatServoCommand(0, 0));
        assertEquals("s090", SpiderTcpClient.formatServoCommand(0, 90));
        assertEquals("z180", SpiderTcpClient.formatServoCommand(7, 180));
        assertEquals("s000", SpiderTcpClient.formatServoCommand(-2, -15));
        assertEquals("z180", SpiderTcpClient.formatServoCommand(99, 999));
    }
}
