package com.example.iotrafparking.repository;

import com.example.iotrafparking.entity.ParkingEvent;
import org.springframework.data.jpa.repository.JpaRepository;
import java.util.List;

public interface ParkingEventRepository extends JpaRepository<ParkingEvent, Long> {
    List<ParkingEvent> findTop100ByOrderByCreatedAtDesc();
    List<ParkingEvent> findTop100ByDeviceIdOrderByCreatedAtDesc(String deviceId);
}
