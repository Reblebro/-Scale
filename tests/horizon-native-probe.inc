// Injected identically into baseline and candidate previews; not shipped.
    if(std::getenv("SCALE_HORIZON_WITNESS")){
        using clock=std::chrono::steady_clock;
        const auto ms=[](clock::duration d){return std::chrono::duration<double,std::milli>(d).count();};
        const auto summarize=[&](const char* label,std::vector<double> frames){
            std::sort(frames.begin(),frames.end());
            double total=0;for(double v:frames)total+=v;
            const auto quantile=[&](double p){return frames[std::min(frames.size()-1,
                std::size_t(std::ceil(p*frames.size())-1))];};
            const std::size_t tail=std::max<std::size_t>(1,std::size_t(std::ceil(.01*frames.size())));
            double slow=0;for(std::size_t i=frames.size()-tail;i<frames.size();++i)slow+=frames[i];
            std::cout<<"WITNESS "<<label<<" frames="<<frames.size()<<" total_ms="<<total
                <<" avg_fps="<<1000*frames.size()/total<<" low1_fps="<<1000*tail/slow
                <<" p95_ms="<<quantile(.95)<<" p99_ms="<<quantile(.99)
                <<" worst_ms="<<frames.back()<<" stage="<<territoryBuildStage
                <<" revision="<<world.revision()<<'\n';
        };
        double firstSiteMs=0;int firstSiteFrame=-1;const auto loadStarted=clock::now();
        const auto renderSample=[&](const char* label){
            std::vector<double> frames;double buildCPU=0,npcCPU=0,drawCPU=0,settleWait=0;
            for(int i=0;i<90;++i){
                const auto t=clock::now();
                updateMicroDistrict();const auto built=clock::now();
                if(firstSiteFrame<0 && territoryBuildStage>=1){
                    firstSiteFrame=i+1;firstSiteMs=ms(built-loadStarted);
                }
                updateGoblin(1./60);const auto npc=clock::now();
                draw(640,360);const auto submitted=clock::now();
                renderer.settle();const auto finished=clock::now();
                buildCPU+=ms(built-t);npcCPU+=ms(npc-built);
                drawCPU+=ms(submitted-npc);settleWait+=ms(finished-submitted);
                const double dt=ms(finished-t);
                frames.push_back(dt);frameDuration(dt/1000);
            }
            summarize(label,std::move(frames));
            std::cout<<"WITNESS phases_"<<label<<" construction_cpu_ms="<<buildCPU
                <<" npc_cpu_ms="<<npcCPU<<" draw_submission_ms="<<drawCPU
                <<" finish_wait_ms="<<settleWait<<'\n';
        };
        // First frames are actual incremental construction and GL rendering.
        renderSample("loading");
        renderer.screenshot(path.string()+"-loading.ppm");
        // Time completion separately from renderer throttling; this is real
        // World::apply/collision matter, not a mock blueprint-only benchmark.
        const auto started=clock::now();
        std::size_t batches=0;
        while(territoryBuildStage<1 && batches<200000){
            updateMicroDistrict();++batches;
        }
        if(territoryBuildStage<1)throw std::runtime_error("Horizon first settlement did not complete");
        if(firstSiteFrame<0){firstSiteMs=ms(clock::now()-loadStarted);}
        std::cout<<"WITNESS first_site_remaining build_ms="<<ms(clock::now()-started)
                 <<" batches="<<batches<<" stage="<<territoryBuildStage
                 <<" first_site_wall_ms="<<firstSiteMs<<" first_site_frame="<<firstSiteFrame<<'\n';
        const int village=territoryOrder[0],district=settlement::Territories::district(village);
        const int w=district==0?settlement::Fortress::width:settlement::Territories::outpostWidth;
        const int d=district==0?settlement::Fortress::depth:settlement::Territories::outpostDepth;
        const int h=district==0?settlement::Fortress::height:settlement::Territories::outpostHeight;
        const auto anchor=floorCell(settlement::Territories::origin(village,*world.seed,territoryFocus)*subdivisions(FineDepth));
        std::uint64_t digest=1469598103934665603ULL;
        for(int z=0;z<d;++z)for(int x=0;x<w;++x)for(int y=-4;y<h;++y){
            const Cell pos=anchor+Cell{x,y,z};
            const int material=world.sample(FineDepth,pos).id;
            digest^=std::uint64_t(material*2+world.architectural({pos,FineDepth,material}));
            digest*=1099511628211ULL;
        }
        std::cout<<"WITNESS physical_site village="<<village<<" checksum="<<digest<<'\n';
        // Use the first completed city while other settlements stream.
        feet=settlement::Territories::point(village,-14,3,d*.5,*world.seed,territoryFocus);
        yaw=Pi/2;pitch=-.10;
        renderSample("inhabited_loading");
        renderer.screenshot(path.string()+"-inhabited.ppm");
        return;
    }
