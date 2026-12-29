package com.example.iotrafparking.dto;

import jakarta.validation.constraints.NotBlank;
import jakarta.validation.constraints.NotNull;

public record ParkingStatusRequest(
    @NotBlank String deviceId,
    @NotBlank String state,
    @NotNull Boolean irDetected,
    @NotNull Double distanceCm,
    @NotNull Boolean gateOpen,
    @NotNull Integer currentCostRsd,
    @NotNull Long currentSessionSeconds,
    @NotNull Long lastSessionSeconds,
    @NotNull Integer lastSessionCostRsd,
    @NotNull Integer pricePerIntervalRsd,
    @NotNull Long uptimeSeconds
) {}
