package com.orbitlab.backend.repository;

import com.orbitlab.backend.model.entity.AstronomicalTarget;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.stereotype.Repository;

import java.util.Optional;

@Repository
public interface AstronomicalTargetRepository
        extends JpaRepository<AstronomicalTarget, String> {

    Optional<AstronomicalTarget> findByTargetId(
            String targetId
    );

    Page<AstronomicalTarget>
    findByNameContainingIgnoreCase(
            String name,
            Pageable pageable
    );

    Page<AstronomicalTarget>
    findByTargetTypeIgnoreCase(
            String targetType,
            Pageable pageable
    );

    Page<AstronomicalTarget>
    findByApparentMagnitudeLessThanEqual(
            Double magnitude,
            Pageable pageable
    );

    Page<AstronomicalTarget>
    findByDeclinationDegBetween(
            double minimumDeclination,
            double maximumDeclination,
            Pageable pageable
    );

    long countByTargetTypeIgnoreCase(
            String targetType
    );
}