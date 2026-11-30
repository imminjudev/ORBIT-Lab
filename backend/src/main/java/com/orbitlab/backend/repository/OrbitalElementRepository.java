package com.orbitlab.backend.repository;

import com.orbitlab.backend.model.entity.OrbitalElement;
import com.orbitlab.backend.model.enums.OrbitFormat;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.stereotype.Repository;

import java.time.LocalDateTime;
import java.util.Optional;

@Repository
public interface OrbitalElementRepository
        extends JpaRepository<OrbitalElement, Long> {

    Page<OrbitalElement>
    findBySatellite_NoradIdOrderByEpochUtcDescIdDesc(
            Long noradId,
            Pageable pageable
    );

    Optional<OrbitalElement>
    findFirstBySatellite_NoradIdOrderByEpochUtcDescIdDesc(
            Long noradId
    );

    Optional<OrbitalElement>
    findFirstBySatellite_NoradIdAndEpochUtcLessThanEqualOrderByEpochUtcDescIdDesc(
            Long noradId,
            LocalDateTime epochUtc
    );

    Page<OrbitalElement>
    findBySatellite_NoradIdAndEpochUtcBetweenOrderByEpochUtcAscIdAsc(
            Long noradId,
            LocalDateTime startUtc,
            LocalDateTime endUtc,
            Pageable pageable
    );

    Page<OrbitalElement> findByOrbitFormat(
            OrbitFormat orbitFormat,
            Pageable pageable
    );

    long countBySatellite_NoradId(
            Long noradId
    );

    boolean existsBySatellite_NoradId(
            Long noradId
    );
}