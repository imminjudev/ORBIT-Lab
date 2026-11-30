package com.orbitlab.backend.repository;

import com.orbitlab.backend.model.entity.ObservationStation;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.stereotype.Repository;

@Repository
public interface ObservationStationRepository
        extends JpaRepository<ObservationStation, Long> {

    Page<ObservationStation>
    findByNameContainingIgnoreCase(
            String name,
            Pageable pageable
    );

    Page<ObservationStation>
    findByLatitudeDegBetween(
            double minimumLatitude,
            double maximumLatitude,
            Pageable pageable
    );

    Page<ObservationStation>
    findByLatitudeDegBetweenAndLongitudeDegBetween(
            double minimumLatitude,
            double maximumLatitude,
            double minimumLongitude,
            double maximumLongitude,
            Pageable pageable
    );

    boolean existsByNameIgnoreCase(
            String name
    );
}