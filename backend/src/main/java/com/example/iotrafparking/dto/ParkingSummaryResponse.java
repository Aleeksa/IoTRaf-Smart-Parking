package com.example.iotrafparking.dto;

public record ParkingSummaryResponse(
    long totalDevices,
    long occupiedDevices,
    long freeDevices,
    long onlineDevices,
    long openGates
) {}
