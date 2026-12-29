package com.example.iotrafparking.repository;

import com.example.iotrafparking.entity.ParkingStatus;
import org.springframework.data.jpa.repository.JpaRepository;
import java.util.List;
import java.util.Optional;

public interface ParkingStatusRepository extends JpaRepository<ParkingStatus, Long> {
    Optional<ParkingStatus> findByDeviceId(String deviceId);
    List<ParkingStatus> findAllByOrderByDeviceIdAsc();
}
