package com.example.iotrafparking.controller;

import com.example.iotrafparking.dto.ParkingStatusRequest;
import com.example.iotrafparking.dto.ParkingStatusResponse;
import com.example.iotrafparking.service.ParkingService;
import jakarta.validation.Valid;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.http.HttpStatus;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.server.ResponseStatusException;

import java.util.Map;

@RestController
@RequestMapping("/api/device")
public class DeviceController {
    private final ParkingService parkingService;
    private final String apiKey;

    public DeviceController(ParkingService parkingService,
                            @Value("${parking.device-api-key:}") String apiKey) {
        this.parkingService = parkingService;
        this.apiKey = apiKey;
    }

    @GetMapping("/health")
    public Map<String, String> health() {
        return Map.of("status", "OK", "deviceApi", "IoTRaf Smart Parking");
    }

    @PostMapping("/parking/status")
    public ParkingStatusResponse receiveStatus(@Valid @RequestBody ParkingStatusRequest request,
                                               @RequestHeader(value = "X-API-Key", required = false) String suppliedKey) {
        if (!apiKey.isBlank() && !apiKey.equals(suppliedKey)) {
            throw new ResponseStatusException(HttpStatus.UNAUTHORIZED, "Neispravan API kljuc");
        }
        return parkingService.updateStatus(request);
    }
}
