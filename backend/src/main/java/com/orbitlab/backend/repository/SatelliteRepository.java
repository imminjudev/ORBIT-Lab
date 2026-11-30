package com.orbitlab.backend.repository;

import com.orbitlab.backend.model.entity.Satellite;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.stereotype.Repository;

import java.util.Optional;

@Repository
public interface SatelliteRepository
        extends JpaRepository<Satellite, Long> {

    Page<Satellite> findByNameContainingIgnoreCase(
            String name,
            Pageable pageable
    );

    Optional<Satellite> findByNoradId(
            Long noradId
    );

    Page<Satellite> findByInternationalDesignator(
            String internationalDesignator,
            Pageable pageable
    );

    boolean existsByNoradId(
            Long noradId
    );

    long countByNameContainingIgnoreCase(
            String name
    );
}